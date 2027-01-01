/* Wi-Fi, IP services and SSH sessions. Everything runs from core 1's main loop. */
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/rand.h"
#include "pico/cyw43_arch.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "lwip/tcp.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/mem.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/timeouts.h"
#include "lwip/apps/sntp.h"
#include "lwip/priv/tcp_priv.h"
#include "netif/ethernet.h"
#include "lwip/etharp.h"
#include "lwip/icmp.h"
#include "lwip/prot/icmp.h"
#include "lwip/prot/tcp.h"
#include "lwip/inet_chksum.h"
#include "lwip/init.h"
#include "crypto/monocypher.h"
#include "crypto/monocypher-ed25519.h"
#include "ssh.h"
#include "bt.h"
#include "net.h"
#include "shm.h"
#define mbx ((struct shm *)SHM_ADDR)
static char host[24] = "pico";		/* also NAME.local */

uint8_t ssh_host_key[64], ssh_host_pub[32];
static uint8_t pw_salt[16], pw_want[32];
static uint8_t web_salt[16], web_want[16], web_seen[16];	/* the page's password; web_seen: what a browser sent when it was right, so that the slow hash runs once */
static bool have_key, have_pw, have_web, listening, awake, lwip_up, radio, want_wifi, services;
static char wifi_ssid[33], wifi_pass[64];
static uint32_t country = CYW43_COUNTRY_WORLDWIDE;
static bool own;				/* the network is ours: the board is the access point */
static bool sae;				/* WPA3; tried in turn with WPA2, so either kind of router will do */
static uint8_t failures;		/* since the last connection */
static uint32_t next_try;		/* when to join again unless the link is up by then */
static struct netif *nif;

/* What a connection needs only while it lasts lies in a page that Linux lends (shm.h): keys, packets, rings. */
struct room { struct ssh s; uint8_t in[512], out[1024]; };
#define CMDLEN 608			/* the command lies at the end of the packet buffer: Linux copies it before the next large packet */
_Static_assert(sizeof(struct room) <= 4096, "one page");
#define LEAN offsetof(struct ssh, key_in)	/* the fields that web requests and calls use, too */
struct conn {
	struct tcp_pcb *pcb;
	struct pbuf *q;			/* received, not yet consumed */
	bool peer_gone, ready;
	uint8_t kind;			/* what the slot serves */
	uint32_t left;			/* WEB: body bytes still to come; OUT: when it began; SSH: when it last sent */
	uint32_t held;			/* input written to the ring but not shown to Linux yet */
	struct ssh *s;			/* in the page; NULL without one */
};
enum { SSH, WEB, OUT, TUN, HCI };		/* OUT: a program here has called somebody; TUN: one that carries the packets of a network of its own; HCI: Bluetooth */
static struct conn conn[NSLOT];
static bool idle(int i) { struct conn *c = &conn[i]; return !c->s && !c->pcb && !c->q && !mbx->sess[i].st && mbx->sess[i].lend == LEND_NONE; }
static uint32_t poor;			/* when Linux last had no memory to lend */
/* A free slot with its page, or NULL. The driver answers in microseconds, whatever the programs do. */
static struct conn *take(uint8_t kind)
{
	int i; uint32_t t0 = time_us_32(); struct sess *e; struct port *p; struct room *m; struct conn *c;
	for (i = 0; i < NSLOT && !idle(i); i++) ;
	if (i == NSLOT) return NULL;
	c = &conn[i]; e = &mbx->sess[i]; p = &mbx->port[1 + i];
	e->lend = LEND_WANT; __dmb(); net_bell();
	/* Linux may be waiting for us with its interrupts off, while it writes a file: that comes first, or both would wait. */
	while (e->lend == LEND_WANT && time_us_32() - t0 < 20000) if (flash_turn()) t0 = time_us_32();
	__dmb(); if (e->lend != LEND_LENT) { if (e->lend == LEND_REFUSED) e->lend = LEND_NONE; poor = ssh_ms() | 1; return NULL; }
	m = e->mem; memset(c, 0, sizeof *c); memset(&m->s, 0, LEAN); c->s = &m->s; c->s->slot = i; c->kind = kind;
	p->osz = sizeof m->out; p->isz = sizeof m->in; p->out = m->out; p->in = m->in; p->eof = p->gone = 0; p->size = 0; e->cmd = (char *)m->s.rx + SSH_RX - CMDLEN;
	return c;
}
static void give(int i)
{
	struct sess *e = &mbx->sess[i];
	mbx->port[1 + i].open = 0; __dmb(); crypto_wipe(conn[i].s, sizeof(struct room)); conn[i].s = NULL; __dmb(); e->lend = LEND_BACK; __dmb(); net_bell();
}

/* ---- environment for ssh.c ---- */
/* How much can be sent for sure: a packet that is encrypted has to go out, so the memory for it is checked first.
 * SURE bytes under way are kept for every connection, also for those that are still to come; what is left over goes to
 * whoever sends most. So people who do not listen can hold their share for ever, but never that of the others. */
#define SURE 640u
#define SPARE (MEM_SIZE - 900u - NSLOT * (SURE + 300))	/* 300: headers of small packets */
static uint32_t under_way(struct conn *c) { return c->pcb ? TCP_SND_BUF - tcp_sndbuf(c->pcb) : 0; }
size_t ssh_room(struct ssh *s)
{
	struct conn *c = &conn[s->slot]; void *t; uint32_t users = 0, share = SPARE, sent = 0;
	if (!c->pcb || mbx->sess[s->slot].st == 1) return 0;	/* 1: init still has to read the command */
	for (int i = 0; i < NSLOT; i++) { users += conn[i].pcb != NULL; if (&conn[i] != c && (sent = under_way(&conn[i])) > SURE) share -= MIN(share, sent - SURE); }
	sent = under_way(c); share = MIN(SURE + share, TCP_SND_BUF);
	if (sent >= share || tcp_sndqueuelen(c->pcb) + 3u > MIN(MEMP_NUM_TCP_SEG / users, TCP_SND_QUEUELEN)) return 0;
	share = MIN(share - sent, SSH_TX); if (!(t = mem_malloc(share + 240))) return 0;
	mem_free(t); return share;
}
void ssh_out(struct ssh *s, const void *d, size_t n)
{
	struct conn *c = &conn[s->slot];
	if (c->pcb && tcp_write(c->pcb, d, n, TCP_WRITE_FLAG_COPY) != ERR_OK) s->dead = true;
}
static struct port *port_of(struct ssh *s) { return &mbx->port[1 + s->slot]; }
bool ch_runs(struct ssh *s) { return mbx->sess[s->slot].st == 2; }
size_t ch_room(struct ssh *s) { struct port *p = port_of(s); struct conn *c = &conn[s->slot]; return p->isz - (p->in_w + c->held - p->in_r); }
void ch_put(struct ssh *s, const uint8_t *d, size_t n)
{
	struct port *p = port_of(s); struct conn *c = &conn[s->slot]; uint32_t w = p->in_w + c->held;
	size_t at = w % p->isz, a = MIN(n, p->isz - at); memcpy(p->in + at, d, a); memcpy(p->in, d + a, n - a);
	c->held += n;
}
size_t ch_get(struct ssh *s, uint8_t *d, size_t max)
{
	struct port *p = port_of(s); struct conn *c = &conn[s->slot]; uint32_t r = p->out_r, n = MIN(p->out_w - r, max);
	/* programs write in small pieces: give them 5 ms to fill a packet */
	if (c->kind == SSH && n < max && mbx->sess[s->slot].st == 2 && ssh_ms() - c->left < 5) return 0;
	if (n && c->kind == SSH) c->left = ssh_ms();
	__dmb();
	uint32_t at = r % p->osz, a = MIN(n, p->osz - at); memcpy(d, p->out + at, a); memcpy(d + a, p->out, n - a);
	__dmb(); p->out_r = r + n; __dmb();
	if (n && p->stall) net_bell();
	return n;
}
static bool ch_waits(struct ssh *s) { struct port *p = port_of(s); return p->out_w != p->out_r; }	/* output that nobody takes */
void ch_start(struct ssh *s, const char *cmd, size_t n)
{
	struct sess *e = &mbx->sess[s->slot]; struct port *p = port_of(s);
	p->out_r = p->out_w; p->open = 1; p->eof = 0;
	if (cmd) memcpy(e->cmd, cmd, n);
	e->cmd[n] = 0;
	e->tty = s->pty; e->hup = 0; e->status = 0; __dmb(); e->st = 1;
	mbx->wake = 1; net_bell();
}
void ch_size(struct ssh *s, uint32_t cols, uint32_t rows) { port_of(s)->size = (cols & 0xffff) | rows << 16; net_bell(); }
int ch_exit(struct ssh *s)
{ struct sess *e = &mbx->sess[s->slot]; struct port *p = port_of(s); return e->st == 3 && p->out_r == p->out_w ? e->status : -1; }
bool ssh_check_pw(const uint8_t *pw, size_t n)
{ uint8_t h[32]; if (!have_pw || !n) return false; pw_hash(h, (const char *)pw, n, pw_salt); return !crypto_verify32(h, pw_want); }
static uint8_t login_key[4][32], login_keys, login_only;	/* bit per key in use; and per key with a command of its own */
int ssh_only(const uint8_t key[32]) { for (int i = 0; i < 4; i++) if (login_keys >> i & 1 && login_only >> i & 1 && !memcmp(login_key[i], key, 32)) return i + 1; return 0; }
int ssh_check_key(const uint8_t key[32]) { for (int i = 0; i < 4; i++) if (login_keys >> i & 1 && !memcmp(login_key[i], key, 32)) return i + 1; return 0; }
const char *ssh_methods(void) { return !login_keys ? "password" : have_pw ? "publickey,password" : "publickey"; }
void ssh_rand(void *d, size_t n) { uint8_t *p = d; while (n) { uint32_t r = get_rand_32(); size_t k = MIN(n, 4u); memcpy(p, &r, k); p += k; n -= k; } }
uint32_t ssh_ms(void) { return to_ms_since_boot(get_absolute_time()); }

/* ---- who guesses passwords has to wait: an address with five wrong ones is refused for 5 s, then 10, 20.. up to 320 ---- */
static struct { uint32_t ip, when; } strike[6];		/* when: end of the wait in ms, how many wrong ones in the low 8 bits */
static uint32_t addr_of(const struct tcp_pcb *pcb) { return pcb ? ip4_addr_get_u32(ip_2_ip4(&pcb->remote_ip)) : 0; }
static uint32_t locked(uint32_t ip)	/* for how many seconds more */
{
	for (unsigned i = 0; i < count_of(strike); i++) if (strike[i].ip == ip && ip) { int32_t left = strike[i].when - ssh_ms(); return left > 0 && left < 330000 ? left / 1000 + 1 : 0; }
	return 0;
}
/* ---- the list of logins, for `last`: in the mailbox, since there is no room here ---- */
static uint32_t secs(void) { return time_us_64() / 1000000; }
static void came_in(uint32_t ip, int how, int slot)	/* the page asks for its password again and again: one line for each address */
{
	struct visit *v; if (how == 'w') for (v = mbx->visit; v < mbx->visit + NVISIT; v++) if (v->how == how && v->ip == ip) { v->out = secs(); return; }
	v = &mbx->visit[mbx->visits % NVISIT]; v->in = secs(); v->out = how == 'w' ? v->in : 0; v->ip = ip; v->how = how; v->slot = slot; __dmb(); mbx->visits++;
}
static void left(int slot) { for (struct visit *v = mbx->visit; v < mbx->visit + NVISIT; v++) if (v->how && !v->out && v->slot == slot) v->out = secs(); }
static void missed(uint32_t ip, int how)
{
	struct miss *m, *k = mbx->miss; for (m = k; m < mbx->miss + NVISIT; m++) { if (m->how == how && m->ip == ip) { k = m; break; } if (m->when < k->when) k = m; }
	if (k->how != how || k->ip != ip) k->n = 0; k->ip = ip; k->how = how; k->when = secs(); if (k->n < 65535) k->n++;
}
static void wrong(uint32_t ip, int how)
{
	unsigned i, k = 0, n; uint32_t now = ssh_ms(), age, old = 0; missed(ip, how);
	for (i = 0; i < count_of(strike); i++) { if (strike[i].ip == ip) break; age = strike[i].ip ? now - strike[i].when + 330000 : ~0u; if (age >= old) old = age, k = i; }
	if (i == count_of(strike)) strike[i = k].ip = ip, strike[i].when = 0;	/* in place of the one that has been quiet for longest */
	n = strike[i].when & 255; if ((int32_t)(now - strike[i].when) > 600000) n = 0;	/* ten quiet minutes and all is forgotten */
	if (n < 255) n++;
	strike[i].when = ((now + (n < 5 ? 0 : 5000u << MIN(n - 5, 6u))) & ~255u) | n;
}
static void right(uint32_t ip) { for (unsigned i = 0; i < count_of(strike); i++) if (strike[i].ip == ip) strike[i].ip = 0; }
void ssh_login(struct ssh *s, int how) { uint32_t ip = addr_of(conn[s->slot].pcb); if (how) right(ip), came_in(ip, how, s->slot); else wrong(ip, 'p'); }
bool ssh_wait(struct ssh *s) { return locked(addr_of(conn[s->slot].pcb)); }

/* ---- TCP glue ---- */
static err_t on_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
	struct conn *c = arg;
	if (!c) { if (p) tcp_recved(pcb, p->tot_len), pbuf_free(p); return ERR_OK; }
	if (!p) { c->peer_gone = true; return ERR_OK; }
	if (c->q) pbuf_cat(c->q, p); else c->q = p;
	return ERR_OK;
}
static void on_err(void *arg, err_t err) { struct conn *c = arg; if (c) c->pcb = NULL, c->peer_gone = true; }
static int strangers(uint32_t ip)	/* connections from there that have not logged in yet */
{ int n = 0; for (int i = 0; i < NSLOT; i++) n += conn[i].s && conn[i].kind == SSH && !conn[i].s->authed && addr_of(conn[i].pcb) == ip; return n; }
static bool crowd(uint32_t ip)	/* somebody who has been wrong there, and is trying again already: six at once would leave no place to others */
{
	unsigned i; for (i = 0; i < count_of(strike) && !(strike[i].ip == ip && (strike[i].when & 255) > 2 && (int32_t)(ssh_ms() - strike[i].when) < 600000); i++) ;
	return i < count_of(strike) && strangers(ip);
}
static uint32_t told;				/* when somebody was last told to wait */
static err_t on_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
	int n = 0; struct conn *c = NULL; const uint8_t *p; size_t k; char why[64]; uint32_t wait;
	if (err != ERR_OK || !pcb) return ERR_VAL;
	for (int i = 0; i < NSLOT; i++) n += conn[i].s && conn[i].kind == SSH;
	if ((wait = locked(addr_of(pcb)))) ;	/* before the key exchange, which is what costs time */
	else if (n < NSSH && !crowd(addr_of(pcb))) c = take(SSH);
	else for (int i = 0; i < NSLOT; i++) if (conn[i].s && conn[i].kind == SSH && !conn[i].s->authed && ssh_ms() - conn[i].s->born > 20000) conn[i].s->dead = true;	/* full: who does not log in makes room */
	tcp_recv(pcb, on_recv); tcp_nagle_disable(pcb);
	if (!c) {		/* the client shows the reason */
		if (wait || crowd(addr_of(pcb))) told = ssh_ms();
		if (wait) sprintf(why, "too many wrong passwords, wait %lu seconds", (unsigned long)wait); else if (crowd(addr_of(pcb))) strcpy(why, "one login at a time after a wrong password"); else if (n == NSSH) sprintf(why, "all %d sessions are in use", NSSH); else strcpy(why, "not enough memory for another session");
		k = ssh_refusal(why, &p); tcp_write(pcb, p, k, TCP_WRITE_FLAG_COPY);
		if (tcp_close(pcb) == ERR_OK) return ERR_OK;
		tcp_abort(pcb); return ERR_ABRT;
	}
	c->pcb = pcb; tcp_arg(pcb, c); tcp_err(pcb, on_err);
	ip_set_option(pcb, SOF_KEEPALIVE); pcb->keep_idle = 60000; pcb->keep_intvl = 10000; pcb->keep_cnt = 4;
	ssh_open(c->s, c->s->slot); return ERR_OK;
}
/* ---- web page: a request waits here until a Linux session is free to answer it ---- */
#define NWEB 3
static struct web { struct tcp_pcb *pcb; struct pbuf *q; bool gone; uint32_t t0; } web[NWEB];
static struct tcp_pcb *web_pcb;
static err_t web_recv(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{ struct web *w = arg; if (!p) w->gone = true; else if (w->q) pbuf_cat(w->q, p); else w->q = p; return ERR_OK; }
static void web_err(void *arg, err_t err) { struct web *w = arg; w->pcb = NULL; w->gone = true; }
static err_t web_accept(void *arg, struct tcp_pcb *pcb, err_t err)
{
	if (err != ERR_OK || !pcb) return ERR_VAL;
	for (struct web *w = web; w < web + NWEB; w++) if (!w->pcb && !w->q) {
		w->pcb = pcb; w->gone = false; w->t0 = ssh_ms(); tcp_backlog_delayed(pcb);
		tcp_arg(pcb, w); tcp_recv(pcb, web_recv); tcp_err(pcb, web_err); return ERR_OK;
	}
	tcp_abort(pcb); return ERR_ABRT;
}
static void web_drop(struct web *w, const char *why)
{
	struct tcp_pcb *pcb = w->pcb;
	if (pcb) {
		tcp_backlog_accepted(pcb);
		if (w->q) tcp_recved(pcb, w->q->tot_len);
		if (why) tcp_write(pcb, why, strlen(why), 0);
		tcp_arg(pcb, NULL); tcp_recv(pcb, on_recv); tcp_err(pcb, NULL);
		if (tcp_close(pcb) != ERR_OK) tcp_abort(pcb);
	}
	if (w->q) pbuf_free(w->q);
	memset(w, 0, sizeof *w);
}
static int header(struct pbuf *q, int end, const char *name, char *o, int max)	/* NAME: in small letters, with the colon; -1 when it is not there */
{
	int i = pbuf_memfind(q, "\r\n", 2, 0), k, c;
	for (; i < end; i = pbuf_memfind(q, "\r\n", 2, i)) {
		i += 2; for (k = 0; name[k] && (pbuf_get_at(q, i + k) | 32) == name[k]; k++) ;
		if (name[k]) continue;
		for (i += k; pbuf_get_at(q, i) == ' '; i++) ;
		for (k = 0; i < end && (c = pbuf_get_at(q, i)) != '\r' && k < max - 1; i++) o[k++] = c;
		o[k] = 0; return k;
	}
	return -1;
}
/* A page from elsewhere, open in somebody's browser, must not reach the board through it. It cannot do so under the
 * board's name (Origin says where it comes from), nor with a name of its own that leads to this address (Host). */
static bool local_name(const char *h)
{
	static const char *const end[] = { ".local", ".lan", ".home", ".internal", ".arpa", ".ts.net" }; size_t n = strcspn(h, ":"), k;
	if (h[0] == '[' || strspn(h, "0123456789.") == n || !memchr(h, '.', n)) return true;
	for (unsigned i = 0; i < count_of(end); i++) if ((k = strlen(end[i])) < n && !strncasecmp(h + n - k, end[i], k)) return true;
	return false;
}
static int b64(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; }
static const char *web_refusal(struct web *w, int end)	/* NULL: the request may pass */
{
	static const char home[] = "HTTP/1.0 302 Found\r\nLocation: http://192.168.4.1/\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",	/* in our own network every name leads here: a phone that tries whether there is internet shows the page */
		foreign[] = "HTTP/1.0 403 Forbidden\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\nthis request comes from the page of another site, or under a name that is not of this network\n",
		ask[] = "HTTP/1.0 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"PicoLinux\", charset=\"UTF-8\"\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\nthe board wants its web password; any user name will do\n",
		later[] = "HTTP/1.0 429 Too Many Requests\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\ntoo many wrong passwords, wait a little\n";
	char b[200], o[96], *p; uint8_t h[32]; struct sha256 c; uint32_t ip = addr_of(w->pcb), a = 0; int n, i, v, bits = 0; bool same;
	if ((n = header(w->q, end, "host:", b, 80)) >= 0 && (n > 78 || !local_name(b))) return own ? home : foreign;	/* 79: it was cut, and what is missing may matter */
	if (header(w->q, end, "origin:", o, sizeof o) >= 0 && (n < 0 || !(p = strstr(o, "//")) || strcasecmp(p + 2, b))) return foreign;
	if (!have_web) return NULL;
	if (locked(ip)) return later;
	if (header(w->q, end, "authorization:", b, sizeof b) < 7 || strncasecmp(b, "basic ", 6)) return ask;
	sha256_init(&c); sha256_add(&c, web_salt, 16); sha256_add(&c, b + 6, strlen(b + 6)); sha256_end(&c, h);
	if (crypto_verify16(h, web_seen)) {
		uint8_t seen[16]; memcpy(seen, h, 16);
		for (n = 0, i = 6; (v = b64(b[i])) >= 0; i++) { a = a << 6 | v; if ((bits += 6) >= 8) bits -= 8, b[n++] = a >> bits; }	/* in place: it gets shorter */
		b[n] = 0; p = strchr(b, ':'); same = false;
		if (p && p[1]) pw_hash(h, p + 1, strlen(p + 1), web_salt), same = !crypto_verify16(h, web_want);
		crypto_wipe(b, sizeof b); if (!same) { wrong(ip, 'w'); return ask; }
		memcpy(web_seen, seen, 16); came_in(ip, 'w', NSLOT);	/* wrong ones for SSH are not forgiven here */
	}
	return NULL;
}
static void web_poll(struct web *w)
{
	static const char bad[] = "HTTP/1.0 400 Bad Request\r\n\r\n", busy[] = "HTTP/1.0 503 Busy\r\n\r\nall connections are in use\n";
	uint32_t age = ssh_ms() - w->t0; uint16_t end; char b[300], *p; const char *no; size_t n;
	if (!w->pcb && !w->q) return;
	if (w->gone) { web_drop(w, NULL); return; }
	if (!w->q || (end = pbuf_memfind(w->q, "\r\n\r\n", 4, 0)) == 0xffff) {
		if (age > 8000 || (w->q && w->q->tot_len > 1800)) web_drop(w, w->q ? bad : NULL);
		return;
	}
	if (poor && ssh_ms() - poor < 300) return;
	/* "GET /path HTTP/1.1" becomes "web GET '/path' LENGTH"; nothing gets through that would end the quotes */
	memcpy(b, "web ", 4); n = 4 + pbuf_copy_partial(w->q, b + 4, 280, 0); b[n] = 0;
	p = strstr(b, " HTTP/");
	if (!p || (strncmp(b + 4, "GET /", 5) && strncmp(b + 4, "POST /", 6))) { web_drop(w, bad); return; }
	*p = 0; p = strchr(b, '/'); memmove(p + 1, p, strlen(p) + 1); *p = '\'';
	for (p++; *p; p++) if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr("/?,=._-%&+:~@", *p))) { web_drop(w, bad); return; }
	if ((no = web_refusal(w, end))) { web_drop(w, no); return; }
	n = 0; for (int i = 0; i < NSLOT; i++) n += conn[i].s && conn[i].kind == WEB;
	struct conn *c = n < NWEB ? take(WEB) : NULL; char len[12] = ""; if (!c) { if (age > 8000) web_drop(w, busy); return; }
	header(w->q, end, "content-length:", len, 8);
	c->left = strtoul(len, NULL, 10); p += sprintf(p, "' %lu", (unsigned long)c->left);
	if ((c->pcb = w->pcb)) tcp_backlog_accepted(c->pcb);
	tcp_recved(c->pcb, end + 4); c->q = pbuf_free_header(w->q, end + 4);
	tcp_arg(c->pcb, c); tcp_recv(c->pcb, on_recv); tcp_err(c->pcb, on_err);
	c->s->born = ssh_ms(); if (c->pcb) ip_set_option(c->pcb, SOF_KEEPALIVE), c->pcb->keep_idle = 20000, c->pcb->keep_intvl = 5000, c->pcb->keep_cnt = 3;
	memset(w, 0, sizeof *w);
	ch_start(c->s, b, p - b);
}
static void web_service(struct conn *c)
{
	uint8_t b[256]; size_t n;
	while (c->q) {
		n = MIN(MIN(c->q->len, c->left), ch_room(c->s));
		if (n) ch_put(c->s, c->q->payload, n), c->left -= n, c->s->born = ssh_ms();
		else if (!c->left) n = c->q->len;	/* nothing is expected after the body */
		else break;
		if (c->pcb) tcp_recved(c->pcb, n);
		c->q = pbuf_free_header(c->q, n);
	}
	while ((n = MIN(ssh_room(c->s), sizeof b)) && (n = ch_get(c->s, b, n))) ssh_out(c->s, b, n), c->s->born = ssh_ms();
	if (ssh_ms() - c->s->born > ((c->left || ch_waits(c->s)) ? 15000 : 120000)) c->s->dead = true;	/* the other side sends or takes nothing any more, or the program has nothing to say: the place is for others */
	if (ch_exit(c->s) >= 0) c->s->dead = true;	/* answered: close */
}
/* ---- calls to other computers: the program talks through the slot's terminal ---- */
static err_t out_up(void *arg, struct tcp_pcb *pcb, err_t err) { ((struct conn *)arg)->s->started = true; return ERR_OK; }
static void out_call(struct conn *c, const ip_addr_t *ip)
{
	if (!(c->pcb = tcp_new_ip_type(IPADDR_TYPE_ANY))) { c->peer_gone = true; return; }
	tcp_arg(c->pcb, c); tcp_recv(c->pcb, on_recv); tcp_err(c->pcb, on_err); tcp_nagle_disable(c->pcb);
	if (tcp_connect(c->pcb, ip, c->s->peer_chan, out_up) != ERR_OK) { tcp_abort(c->pcb); c->pcb = NULL; c->peer_gone = true; }
}
static void out_found(const char *name, const ip_addr_t *ip, void *arg)
{	/* arg: place and beginning of the call. The program may have gone since, and another one may have its place, which wants to go elsewhere */
	struct conn *c = &conn[(uint32_t)arg % NSLOT]; if (c->kind != OUT || c->pcb || !c->s || (c->left * NSLOT | c->s->slot) != (uint32_t)arg) return; if (ip) out_call(c, ip); else c->peer_gone = true;
}
static int out_dial(const char *q, char *r)	/* HOST PORT */
{
	char host[64]; const char *p = strchr(q, ' '); ip_addr_t ip; int i; err_t e; struct port *t; uint32_t port = p ? strtoul(p + 1, NULL, 10) : 0;
	if (!p || p - q > 63 || !port || port > 65535) return -22;	/* above it are marks for servers */
	if (!lwip_up) return -101;
	struct conn *c; poor = 0; if (!(c = take(OUT))) return poor ? -12 : -16;
	i = c->s->slot;
	memcpy(host, q, p - q); host[p - q] = 0;
	c->left = ssh_ms(); c->s->peer_chan = port;
	t = port_of(c->s); t->open = 1;
	e = dns_gethostbyname(host, &ip, out_found, (void *)(c->left * NSLOT | i));
	if (e == ERR_OK) out_call(c, &ip); else if (e != ERR_INPROGRESS) c->peer_gone = true;
	r[0] = '1' + i; r[1] = 0; return 0;
}
/* ---- servers: programs that wait for calls ("accept PORT"). The port is open as long as somebody goes on asking for it. A call is
 * then the same as one that a program here has made, apart from its end: what the program still says is sent after the caller has finished. */
#define WAITS 0x10000u			/* in peer_chan, over the port: nobody has taken it yet */
#define CAME 0x20000u
#define NCAME 5				/* so many at once; the other places are for people */
static err_t in_came(void *arg, struct tcp_pcb *pcb, err_t err)
{
	int came = 0, free_ = 0; struct conn *c; if (err != ERR_OK || !pcb) return ERR_VAL;
	for (int i = 0; i < NSLOT; i++) came += conn[i].s && conn[i].kind == OUT && conn[i].s->peer_chan > 0xffff, free_ += idle(i);
	if (came >= NCAME || free_ < 2 || !(c = take(OUT))) { tcp_abort(pcb); return ERR_ABRT; }
	c->pcb = pcb; c->left = ssh_ms(); c->s->peer_chan = pcb->local_port | WAITS; c->s->started = true; port_of(c->s)->open = 1;
	tcp_arg(pcb, c); tcp_recv(pcb, on_recv); tcp_err(pcb, on_err); tcp_nagle_disable(pcb); ip_set_option(pcb, SOF_KEEPALIVE); pcb->keep_idle = 60000; pcb->keep_intvl = 10000; pcb->keep_cnt = 3;
	mbx->heard++; __dmb(); net_bell(); return ERR_OK;
}
static struct tcp_pcb_listen *in_port(uint32_t port) { struct tcp_pcb_listen *l; for (l = tcp_listen_pcbs.listen_pcbs; l && l->local_port != port; l = l->next) ; return l; }
static int in_accept(const char *q, char *r)
{
	uint32_t port = strtoul(q, NULL, 10); struct tcp_pcb_listen *l; struct tcp_pcb *p; if (!port || port > 65535) return -22; if (!lwip_up) return -101;
	if (!(l = in_port(port))) { if (!(p = tcp_new_ip_type(IPADDR_TYPE_ANY))) return -12; ip_set_option(p, SOF_REUSEADDR); if (tcp_bind(p, IP_ANY_TYPE, port) != ERR_OK) { tcp_close(p); return -98; } if (!(l = (void *)tcp_listen_with_backlog(p, 3))) { tcp_close(p); return -12; } tcp_accept((struct tcp_pcb *)l, in_came); }
	if (l->accept != in_came) return -98;
	l->callback_arg = (void *)ssh_ms();
	for (int i = 0; i < NSLOT; i++) { struct conn *c = &conn[i]; if (c->s && c->kind == OUT && c->s->peer_chan == (port | WAITS)) { c->s->peer_chan = port | CAME; c->left = ssh_ms(); if (!c->pcb) continue; sprintf(r, "%d %s %u", i + 1, ipaddr_ntoa(&c->pcb->remote_ip), c->pcb->remote_port); return 0; } }
	r[0] = 0; return 0;
}
static void in_poll(void) { struct tcp_pcb_listen *l; for (l = tcp_listen_pcbs.listen_pcbs; l; l = l->next) if (l->accept == in_came && ssh_ms() - (uint32_t)l->callback_arg > 5000) { tcp_close((struct tcp_pcb *)l); return; } }
static void out_service(struct conn *c, struct port *p)
{
	uint8_t b[256]; size_t n; bool came = c->s->peer_chan > 0xffff;
	while (c->q && c->ready && (n = MIN(c->q->len, ch_room(c->s)))) { ch_put(c->s, c->q->payload, n); if (c->pcb) tcp_recved(c->pcb, n); c->q = pbuf_free_header(c->q, n); }
	if (c->held) { __dmb(); p->in_w += c->held; c->held = 0; __dmb(); net_bell(); }
	if (c->s->started) while (c->pcb && (n = MIN(ssh_room(c->s), sizeof b)) && (n = ch_get(c->s, b, n))) ssh_out(c->s, b, n);
	if ((came || c->ready) && c->peer_gone && !c->q && !c->held && !p->eof) { p->eof = 1; __dmb(); net_bell(); }	/* the program reads an end */
	if (came && !c->pcb && p->used && !c->s->dead) { c->s->dead = true; p->gone = 1; __dmb(); net_bell(); }
	if (c->peer_gone && c->pcb && !c->q && !came) { tcp_arg(c->pcb, NULL); tcp_err(c->pcb, NULL); if (tcp_close(c->pcb) != ERR_OK) tcp_abort(c->pcb); c->pcb = NULL; }
	if (!c->pcb && c->s->started && p->out_r != p->out_w) { p->out_r = p->out_w; __dmb(); net_bell(); }	/* nobody is there to read it */
	if (p->used) c->s->chan = true;		/* the program has opened the terminal... */
	if (c->s->chan ? !p->used && (p->out_r == p->out_w || !c->pcb) : ssh_ms() - c->left > 10000) {	/* ...and left */
		if (c->q) { if (c->pcb) tcp_recved(c->pcb, c->q->tot_len); pbuf_free(c->q); c->q = NULL; }
		if (c->pcb) { tcp_arg(c->pcb, NULL); tcp_err(c->pcb, NULL); if (tcp_close(c->pcb) != ERR_OK) tcp_abort(c->pcb); c->pcb = NULL; }
		p->open = 0; p->in_r = p->in_w; c->kind = SSH; net_bell();
	}
}
/* ---- tun: a second network interface whose packets a program here carries, and a UDP port for them: what WireGuard and the like need.
 * "tun ADDRESS BITS MTU PORT [NET/BITS ..] [dns ADDRESS]": the other networks that lie behind it, 0.0.0.0/0 for everything that is not in
 * this one, and who is asked for names meanwhile. Through the slot's terminal go frames: u16 length, u8 kind, u8 0, then that many bytes. Kind 0 is an IP
 * packet, kind 1 a datagram: address (4), port (2, low byte first), data. What does not fit is lost, as on any network.
 * Nothing comes before the program's first frame: until then its terminal is not in raw mode and would answer with an echo. Kind 2 is for that, it does nothing. */
static struct netif tnif; static struct udp_pcb *tun_udp; static struct conn *tun; static struct { uint32_t net, mask; } behind[6]; static uint8_t nbehind; static uint32_t tun_dns, old_dns;
struct netif *net_route(const void *to)	/* lwIP asks this before it looks at its own networks: what is near never goes into the tunnel */
{
	uint32_t ip = ip4_addr_get_u32((const ip4_addr_t *)to); struct netif *n; if (!tun || ip == ~0u || (ip & 0xf0) == 0xe0 || (ip & 0xffff) == 0xfea9) return NULL;
	NETIF_FOREACH(n) if (n != &tnif && !ip4_addr_isany_val(*netif_ip4_addr(n)) && !((ip ^ ip4_addr_get_u32(netif_ip4_addr(n))) & ip4_addr_get_u32(netif_ip4_netmask(n)))) return NULL;
	for (int i = 0; i < nbehind; i++) if (!((ip ^ behind[i].net) & behind[i].mask)) return &tnif; return NULL;
}
static void tun_frame(uint8_t kind, const void *head, uint32_t hn, struct pbuf *q)	/* to the program */
{
	uint32_t n = hn + q->tot_len; uint8_t h[4] = { n, n >> 8, kind, 0 }; struct port *p; if (!tun || !tun->s || !tun->ready || n + 4 > ch_room(tun->s)) return;
	p = port_of(tun->s); ch_put(tun->s, h, 4); ch_put(tun->s, head, hn); for (; q; q = q->next) ch_put(tun->s, q->payload, q->len); __dmb(); p->in_w += tun->held; tun->held = 0; __dmb(); net_bell();
}
static err_t tun_out(struct netif *n, struct pbuf *p, const ip4_addr_t *ip) { tun_frame(0, NULL, 0, p); return ERR_OK; }
static err_t tun_init(struct netif *n) { n->name[0] = 't'; n->name[1] = 'n'; n->output = tun_out; n->flags = NETIF_FLAG_LINK_UP; return ERR_OK; }
static void tun_came(void *x, struct udp_pcb *u, struct pbuf *p, const ip_addr_t *a, u16_t port)
{ uint8_t h[6]; uint32_t ip = ip4_addr_get_u32(ip_2_ip4(a)); memcpy(h, &ip, 4); h[4] = port; h[5] = port >> 8; tun_frame(1, h, 6, p); pbuf_free(p); }
static int tun_open(const char *q, char *r)
{
	char a[16]; const char *s = strchr(q, ' '); char *e; ip4_addr_t ip, mask, none = { 0 }; uint32_t bits, mtu, port; struct conn *c; struct port *p; uint8_t *page;
	if (!s || s - q > 15) return -22; memcpy(a, q, s - q); a[s - q] = 0; bits = strtoul(s, &e, 10); mtu = strtoul(e, &e, 10); port = strtoul(e, &e, 10);
	if (!ip4addr_aton(a, &ip) || !bits || bits > 32 || mtu < 576 || mtu > 1500 || port > 65535) return -22;
	if (!lwip_up) return -101;
	if (tun) return -16;
	for (nbehind = 0, tun_dns = 0; *e == ' '; ) {
		bool name = !strncmp(e, " dns ", 5); uint32_t n; ip4_addr_t w; s = e + (name ? 5 : 1); n = strcspn(s, "/ "); if (n > 15) return -22; memcpy(a, s, n); a[n] = 0; if (!ip4addr_aton(a, &w)) return -22; e = (char *)s + n;
		if (name) { tun_dns = ip4_addr_get_u32(&w); continue; } n = *e == '/' ? strtoul(e + 1, &e, 10) : 32; if (n > 32 || nbehind == count_of(behind)) return -22;
		behind[nbehind].mask = n ? lwip_htonl(~0u << (32 - n)) : 0; behind[nbehind].net = ip4_addr_get_u32(&w) & behind[nbehind].mask; nbehind++;
	}
	poor = 0; if (!(c = take(TUN))) return poor ? -12 : -16;
	p = port_of(c->s); page = (uint8_t *)c->s; p->out = page + 1024; p->osz = 1024; p->in = page + 2048; p->isz = 2048; c->left = ssh_ms();	/* more room for what comes in than the others have */
	_Static_assert(LEAN <= 1024, "the fields that all kinds use lie in front of the rings");
	if (!(tun_udp = udp_new()) || udp_bind(tun_udp, IP_ANY_TYPE, port) != ERR_OK) { if (tun_udp) udp_remove(tun_udp), tun_udp = NULL; c->kind = SSH; return -98; }
	udp_bind_netif(tun_udp, nif); udp_recv(tun_udp, tun_came, NULL); old_dns = ip4_addr_get_u32(ip_2_ip4(dns_getserver(0))); ip4_addr_set_u32(&mask, lwip_htonl(~0u << (32 - bits))); netif_add(&tnif, &ip, &mask, &none, NULL, tun_init, ip4_input); tnif.mtu = mtu; netif_set_up(&tnif);
	tun = c; p->open = 1; r[0] = '1' + c->s->slot; r[1] = 0; return 0;
}
static void tun_service(struct conn *c, struct port *p)
{
	uint8_t b[256], h[6]; uint32_t n; struct pbuf *q; struct ssh *s = c->s;	/* s->need: bytes still to come, rlen: bytes that are there, state: kind */
	if (tun_dns && ip4_addr_get_u32(ip_2_ip4(dns_getserver(0))) != tun_dns) { ip_addr_t d; ip_addr_set_ip4_u32(&d, tun_dns); dns_setserver(0, &d); }	/* DHCP may have brought another one */
	for (;;) {
		if (!s->need) { if (p->out_w - p->out_r < 4) break; ch_get(s, h, 4); c->ready = true; s->need = h[0] | h[1] << 8; s->state = h[2]; s->rlen = 0; if (!s->need || s->need > 1520) { s->dead = true; break; } c->q = pbuf_alloc(PBUF_TRANSPORT, s->need, PBUF_POOL); }	/* without memory the packet is read and lost */
		if (!(n = ch_get(s, b, MIN(s->need, sizeof b)))) break;
		if (c->q) pbuf_take_at(c->q, b, n, s->rlen); s->rlen += n; s->need -= n; if (s->need || !(q = c->q)) continue;
		c->q = NULL; if (!s->state) { if (ip4_input(q, &tnif) != ERR_OK) pbuf_free(q); }
		else { if (s->state == 1) { ip_addr_t ip; uint32_t a; if (pbuf_copy_partial(q, h, 6, 0) == 6 && q->tot_len > 6) { memcpy(&a, h, 4); ip_addr_set_ip4_u32(&ip, a); pbuf_remove_header(q, 6); udp_sendto_if(tun_udp, q, &ip, h[4] | h[5] << 8, netif_default); } } pbuf_free(q); }
	}
	if (p->used) s->chan = true;
	if (s->dead || (s->chan ? !p->used : ssh_ms() - c->left > 10000)) { if (c->q) pbuf_free(c->q), c->q = NULL; if (tun_dns) { ip_addr_t d; ip_addr_set_ip4_u32(&d, old_dns); dns_setserver(0, &d); tun_dns = 0; } netif_remove(&tnif); udp_remove(tun_udp); tun_udp = NULL; tun = NULL; p->open = 0; p->gone = 1; p->in_r = p->in_w; p->out_r = p->out_w; c->kind = SSH; __dmb(); net_bell(); }
}
/* ---- hci: Bluetooth's packets, for one program: u16 length, u8 kind, u8 0, then that many bytes. Kind 1 is a command, 2 data, 4 an event.
 * In its page lie the two rings and, between them, the packet under way. What does not fit in the ring waits in the chip.
 * Here, too, the program speaks first. */
#if !NETSIM
static struct conn *hci; static int radio_on(void);
#define HCI_PACKET(s) ((uint8_t *)(s) + 1536)
_Static_assert(BT_MAX + 4 <= 512, "it lies between the rings");
static int hci_open(char *r)
{
	struct conn *c; struct port *p; uint8_t *page; int e; if (hci) return -16;
	if ((e = radio_on())) return -5;
	poor = 0; if (!(c = take(HCI))) return poor ? -12 : -16;
	if (!bt_on()) { c->kind = SSH; return -5; }
	bt_skip();
	p = port_of(c->s); page = (uint8_t *)c->s; p->out = page + 1024; p->osz = 512; p->in = page + 2048; p->isz = 2048; c->left = ssh_ms(); hci = c; p->open = 1; r[0] = '1' + c->s->slot; r[1] = 0; return 0;
}
static void hci_service(struct conn *c, struct port *p)	/* s->need: length of the packet that the program writes, rlen: bytes of it that are here */
{
	struct ssh *s = c->s; uint8_t *b = HCI_PACKET(s); int n; static const uint8_t reset[4] = { 3, 12 };
	if (bt_lost()) s->dead = true;
	while (!s->dead) {
		if (!s->need) { if (p->out_w - p->out_r < 4) break; ch_get(s, b, 4); c->ready = true; s->need = b[0] | b[1] << 8; s->state = b[3] = b[2]; s->rlen = 0; if (!s->need || s->need > BT_MAX) { s->dead = true; break; } }
		if (s->rlen < s->need && !(n = ch_get(s, b + 4 + s->rlen, s->need - s->rlen))) break;
		else if (s->rlen < s->need && (s->rlen += n) < s->need) continue;
		b[3] = s->state; if (!bt_put(b, s->need)) break; s->need = 0;
	}
	if (!s->dead && !s->need && c->ready) while ((n = bt_get(b, ch_room(s)))) { b[2] = b[3]; b[3] = 0; ch_put(s, b, n + 4); __dmb(); p->in_w += c->held; c->held = 0; __dmb(); net_bell(); }
	if (p->used) s->chan = true;
	if (s->dead || (s->chan ? !p->used : ssh_ms() - c->left > 10000)) { memcpy(b + 4, reset, 4); b[3] = 1; if (!bt_lost()) bt_put(b, 3); hci = NULL; p->open = 0; p->gone = 1; p->in_r = p->in_w; p->out_r = p->out_w; c->kind = SSH; __dmb(); net_bell(); }	/* reset: it stops whatever the program had begun */
}
#endif
static int web_listen(bool on)
{
	struct tcp_pcb *l;
	if (!on) { if (web_pcb) tcp_close(web_pcb), web_pcb = NULL; return 0; }
	if (web_pcb) return 0;
	l = tcp_new_ip_type(IPADDR_TYPE_ANY);
	if (!l || tcp_bind(l, IP_ANY_TYPE, 80) != ERR_OK || !(web_pcb = tcp_listen_with_backlog(l, 3))) return -12;
	tcp_accept(web_pcb, web_accept); return 0;
}
static void ssh_service(struct conn *c, int i)
{
	struct sess *e = &mbx->sess[i]; struct port *p = &mbx->port[1 + i];
	if (!c->s) { if (e->lend == LEND_LENT) e->lend = LEND_BACK, __dmb(), net_bell(); else if (e->lend == LEND_REFUSED) e->lend = LEND_NONE; return; }	/* an answer that came too late */
	if (c->kind == TUN) { tun_service(c, p); return; }
#if !NETSIM
	if (c->kind == HCI) { hci_service(c, p); return; }
#endif
	if (c->kind == OUT) { out_service(c, p); if (c->pcb) tcp_output(c->pcb); return; }
	if (c->pcb || c->q || c->peer_gone) {	/* peer_gone alone: the other side has reset the connection */
		if (c->kind == WEB) web_service(c);
		else while (c->q && !c->s->dead) {
			size_t u = ssh_input(c->s, c->q->payload, c->q->len);
			if (!u) break;
			if (c->pcb) tcp_recved(c->pcb, u);
			c->q = pbuf_free_header(c->q, u);
		}
		if (c->kind == SSH) ssh_poll(c->s);
		if (c->pcb && c->pcb->flags & TF_ACK_DELAY && !c->q && (c->kind == SSH ? c->s->rlen : c->left)) c->pcb->flags |= TF_ACK_NOW;	/* half a packet: the rest is sent only when this part is acknowledged */
		if (c->pcb) tcp_output(c->pcb);
		if (c->s->dead || c->peer_gone) {
			struct tcp_pcb *pcb = c->pcb;
			if (c->q) pbuf_free(c->q), c->q = NULL;
			c->pcb = NULL;
			if (pcb) { tcp_arg(pcb, NULL); tcp_err(pcb, NULL); if (c->peer_gone || tcp_close(pcb) != ERR_OK) tcp_abort(pcb); }	/* what nobody will fetch must not take up memory */
			c->peer_gone = false; p->open = 0; __dmb(); net_bell();
			if (e->st == 1 || e->st == 2) { e->hup = 1; __dmb(); mbx->wake = 1; net_bell(); }
		}
	}
	/* a command's input waits until init has set its terminal up */
	if (e->st == 2 && c->held) { __dmb(); p->in_w += c->held; c->held = 0; __dmb(); net_bell(); }
	if (e->st == 2 && !c->held && !p->eof && (c->kind == WEB ? !c->left : c->s->eof_in && !c->s->hold_n && !c->s->pty)) { p->eof = 1; __dmb(); net_bell(); }
	if (e->st == 3 && !c->pcb) { p->open = 0; p->in_r = p->in_w; c->held = 0; __dmb(); e->st = 0; }
	if (!c->pcb && !c->q && !e->st) left(i), give(i);
}
static void ssh_listen(void)
{
	struct tcp_pcb *l;
	if (listening || !lwip_up || !have_key || !(have_pw || login_keys)) return;
	l = tcp_new_ip_type(IPADDR_TYPE_ANY);
	if (!l || tcp_bind(l, IP_ANY_TYPE, 22) != ERR_OK) return;
	l = tcp_listen_with_backlog(l, 2);
	if (l) tcp_accept(l, on_accept), listening = true;
}

/* ---- interface ---- */
void net_set_time(unsigned int sec) { mbx->epoch = sec; __dmb(); mbx->wake = 1; net_bell(); }

#ifdef NETSIM	/* test build: Ethernet frames are passed through RAM by the emulator */
volatile struct { uint32_t len; uint8_t d[1520]; } sim_tx, sim_rx;
static struct netif simif;
static err_t sim_out(struct netif *n, struct pbuf *p)
{ for (int i = 0; sim_tx.len && i < 20000; i++) busy_wait_us(1); if (sim_tx.len) return ERR_IF; pbuf_copy_partial(p, (void *)sim_tx.d, p->tot_len, 0); __dmb(); sim_tx.len = p->tot_len; return ERR_OK; }
static err_t sim_init(struct netif *n)
{
	static const uint8_t mac[6] = { 2, 0x50, 0x4c, 1, 2, 3 };
	n->name[0] = 's'; n->output = etharp_output; n->linkoutput = sim_out; n->mtu = 1500; n->hwaddr_len = 6; memcpy(n->hwaddr, mac, 6);
	n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_ETHERNET | NETIF_FLAG_IGMP; return ERR_OK;
}
static int radio_on(void)
{
	if (radio) return 0;
	lwip_init(); netif_add_noaddr(&simif, NULL, sim_init, ethernet_input); netif_set_hostname(&simif, host); netif_set_default(&simif);
	netif_set_up(&simif); nif = &simif; radio = lwip_up = true; return 0;
}
static void radio_poll(void)
{
	if (sim_rx.len) {
		struct pbuf *p = pbuf_alloc(PBUF_RAW, sim_rx.len, PBUF_POOL);
		if (p) { pbuf_take(p, (void *)sim_rx.d, sim_rx.len); if (simif.input(p, &simif) != ERR_OK) pbuf_free(p); }
		__dmb(); sim_rx.len = 0;
	}
	sys_check_timeouts();
}
static int link_state(void) { return netif_is_link_up(nif) ? (dhcp_supplied_address(nif) ? CYW43_LINK_UP : CYW43_LINK_NOIP) : CYW43_LINK_DOWN; }
static int join(void) { netif_set_link_up(nif); return dhcp_start(nif); }
static void leave(void) { dhcp_release_and_stop(nif); netif_set_link_down(nif); }
static int rssi(void) { return -50; }
void net_off(void) { }
static int led(bool on) { return 0; }
static void eager(uint32_t now) { }
static int scan(char *r, unsigned max, bool start) { return snprintf(r, max, "done\n-50 1 Test Network\n"), 0; }
#else
static int radio_on(void)
{
	int ret;
	if (radio) return 0;
	watchdog_update();		/* loading the radio firmware takes a while */
	if ((ret = cyw43_arch_init_with_country(country))) return ret;
	radio = lwip_up = true;
	cyw43_arch_enable_sta_mode();
	nif = &cyw43_state.netif[CYW43_ITF_STA];
	netif_set_hostname(nif, host);
	cyw43_wifi_pm(&cyw43_state, CYW43_PERFORMANCE_PM); awake = false;
	return 0;
}
static void radio_poll(void) { cyw43_arch_poll(); }
/* While somebody is connected the radio stays awake. Else it sleeps between the beacons of the router and packets wait there for up to a third of a second. */
static void eager(uint32_t now)
{
	static uint32_t last;
	if (own) return;
	if (tcp_active_pcbs) last = now;
	if (awake != (now - last < 5000)) awake = !awake, cyw43_wifi_pm(&cyw43_state, awake ? CYW43_NONE_PM : CYW43_PERFORMANCE_PM);
}
static int link_state(void) { return !own ? cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) : netif_is_link_up(&cyw43_state.netif[CYW43_ITF_AP]) ? CYW43_LINK_UP : CYW43_LINK_DOWN; }
static int join(void)
{
	nif = &cyw43_state.netif[own ? CYW43_ITF_AP : CYW43_ITF_STA];
	if (own) { cyw43_arch_enable_ap_mode(wifi_ssid, wifi_pass[0] ? wifi_pass : NULL, wifi_pass[0] ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN); netif_set_hostname(nif, host); netif_set_default(nif); ap_serve(nif); return 0; }
	netif_set_default(nif); return cyw43_arch_wifi_connect_async(wifi_ssid, wifi_pass[0] ? wifi_pass : NULL, !wifi_pass[0] ? CYW43_AUTH_OPEN : sae ? CYW43_AUTH_WPA3_WPA2_AES_PSK : CYW43_AUTH_WPA2_MIXED_PSK);
}
static void leave(void)
{
	if (nif == &cyw43_state.netif[CYW43_ITF_AP]) { if (services) mdns_off(), services = false; ap_stop(); cyw43_arch_disable_ap_mode(); nif = &cyw43_state.netif[CYW43_ITF_STA]; return; }
	cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA); netif_set_link_down(nif);
}	/* at once, not when the chip says so */
void net_off(void) { if (radio) leave(), gpio_put(CYW43_PIN_WL_REG_ON, 0); }
static int rssi(void) { int32_t r = 0; cyw43_wifi_get_rssi(&cyw43_state, &r); return r; }
static int led(bool on) { return cyw43_gpio_set(&cyw43_state, CYW43_WL_GPIO_LED_PIN, on); }
#define NSCAN 10
static struct { int8_t rssi; uint8_t auth; char ssid[33]; } found[NSCAN];
static int nfound;
static int on_scan(void *env, const cyw43_ev_scan_result_t *r)
{
	int i, n = MIN(r->ssid_len, 32);
	if (!n) return 0;
	for (i = 0; i < nfound; i++) if (!memcmp(found[i].ssid, r->ssid, n) && !found[i].ssid[n]) { found[i].rssi = MAX(found[i].rssi, r->rssi); return 0; }
	if (nfound == NSCAN) { int w = 0; for (i = 1; i < NSCAN; i++) if (found[i].rssi < found[w].rssi) w = i; if (found[w].rssi >= r->rssi) return 0; i = w; }
	else i = nfound++;
	found[i].rssi = r->rssi; found[i].auth = r->auth_mode; memset(found[i].ssid, 0, 33); memcpy(found[i].ssid, r->ssid, n);
	return 0;
}
static int scan(char *r, unsigned max, bool start)
{
	unsigned k = 0; cyw43_wifi_scan_options_t o = { 0 };
	if (start) { nfound = 0; return cyw43_wifi_scan(&cyw43_state, &o, NULL, on_scan); }
	k += snprintf(r, max, cyw43_wifi_scan_active(&cyw43_state) ? "busy\n" : "done\n");
	for (int i = 0; i < nfound && k + 44 < max; i++) k += snprintf(r + k, max - k, "%d %d %s\n", found[i].rssi, found[i].auth != 0, found[i].ssid);
	return 0;
}
#endif

static int refusal;			/* why the last attempt failed; the driver soon forgets it */
static bool due;			/* an attempt is waiting: the chip reports a hang-up late, and that would undo a join */
static void attempt(bool hang_up) { if (hang_up) leave(); due = true; next_try = ssh_ms() + (hang_up ? 500 : 0); }
/* A first refusal may only mean the other kind of security, so it is not reported yet. */
static bool refused(void) { return wifi_pass[0] && !failures && (refusal == CYW43_LINK_BADAUTH || refusal == CYW43_LINK_FAIL); }
void net_poll(void)
{
	uint32_t now = ssh_ms(); int st;
	if (!radio) return;
	radio_poll();
	for (int i = 0; i < NSLOT; i++) ssh_service(&conn[i], i);
	for (int i = 0; i < NWEB; i++) web_poll(&web[i]);
	in_poll();
	if (!want_wifi) return;
	st = link_state();
	if (st == CYW43_LINK_UP && !services) {
		services = true;
		mdns_on(nif, host);
		sntp_stop();	/* it may still run from the network before, and lwIP stops everything when it is set up twice */
		if (!own) { sntp_setoperatingmode(SNTP_OPMODE_POLL); sntp_setservername(0, "pool.ntp.org"); sntp_init(); }
	}
	if (st == CYW43_LINK_UP) {
		static uint32_t was;
		if (was != ip4_addr_get_u32(netif_ip4_addr(nif))) { if (was) mdns_on(nif, host); was = ip4_addr_get_u32(netif_ip4_addr(nif)); }	/* a new address */
		eager(now);
	}
	if (due) {
		if ((int32_t)(now - next_try) >= 0) { due = false; next_try = now + 15000; refusal = join() ? CYW43_LINK_FAIL : 0; }
		return;
	}
	if (st < 0 && !refusal) { refusal = st; if (refused()) next_try = now + 1000; }
	/* Out of range, wrong password, router restarting: try again every 15 s, for ever. A link
	 * that is lost still reads as "joining", so an attempt that leads nowhere counts as well. */
	if (st == CYW43_LINK_UP) next_try = now + 15000, failures = 0, refusal = 0;
	else if ((int32_t)(now - next_try) >= (st == CYW43_LINK_NOIP ? 30000 : st > CYW43_LINK_DOWN ? 15000 : 0)) {
		if (refusal == CYW43_LINK_BADAUTH || refusal == CYW43_LINK_FAIL) sae = !sae;
		if (failures < 255) failures++;
		attempt(st > CYW43_LINK_DOWN);
	}
}

void net_hangup(const char *why)
{ for (int i = 0; i < NSLOT; i++) if (conn[i].pcb && conn[i].kind == SSH) ssh_bye(conn[i].s, why); }

/* ---- names and echo requests, one at a time ---- */
static uint8_t looked;			/* 0 no such name, 1 waiting, 2 found */
static ip4_addr_t look_ip;
static void look_done(const char *name, const ip_addr_t *ip, void *arg) { if (ip) look_ip = *ip, looked = 2; else looked = 0; }
static struct { uint32_t sent, took; uint16_t seq; uint8_t ttl; } echo;	/* sent: when, 0 once it is answered */
static int echo_send(const char *q)	/* ADDRESS NUMBER */
{
	char a[16]; const char *e = strchr(q, ' '); ip4_addr_t ip; struct pbuf *p; struct icmp_echo_hdr *h; err_t r;
	if (!e || e - q > 15) return -22;
	memcpy(a, q, e - q); a[e - q] = 0; if (!ip4addr_aton(a, &ip)) return -22;
	if (!lwip_up || link_state() != CYW43_LINK_UP) return -101;
	if (!(p = pbuf_alloc(PBUF_IP, sizeof *h + 56, PBUF_RAM))) return -12;
	h = p->payload; memset(h, 0x50, p->len); h->type = ICMP_ECHO; h->code = 0; h->chksum = 0; h->id = 0x4c50; h->seqno = echo.seq = lwip_htons(atoi(e + 1));
	h->chksum = inet_chksum(h, p->len); echo.sent = time_us_32() | 1;
	r = ip4_output(p, NULL, &ip, 64, 0, IP_PROTO_ICMP); pbuf_free(p); return r ? -101 : 0;
}
/* One datagram at a time, for wol, logger -n and nc -u: "udp ADDRESS PORT LENGTH:bytes"; an answer waits in `udp_in` until "udpgot" fetches it. */
static struct udp_pcb *udp_out; static struct pbuf *udp_in;
static void on_udp(void *x, struct udp_pcb *u, struct pbuf *p, const ip_addr_t *a, u16_t port) { (void)x; (void)u; (void)a; (void)port; if (udp_in) pbuf_free(p); else udp_in = p; }
static int udp_ask(const char *q, const char *end)
{
	char a[16], *e; const char *s = strchr(q, ' '); ip_addr_t ip; struct pbuf *p; err_t r;
	if (!s || s - q > 15) return -22;
	memcpy(a, q, s - q); a[s - q] = 0; unsigned port = strtoul(s + 1, &e, 10), n = strtoul(e, &e, 10);
	if (!ipaddr_aton(a, &ip) || !port || port > 65535 || *e++ != ':' || !n || e + n > end) return -22;
	if (!lwip_up || link_state() != CYW43_LINK_UP) return -101;
	if (!udp_out) { if (!(udp_out = udp_new())) return -12; ip_set_option(udp_out, SOF_BROADCAST); udp_recv(udp_out, on_udp, NULL); }
	if (udp_in) pbuf_free(udp_in), udp_in = NULL;
	if (!(p = pbuf_alloc(PBUF_TRANSPORT, n, PBUF_RAM))) return -12;
	memcpy(p->payload, e, n); r = udp_sendto(udp_out, p, &ip, port); pbuf_free(p); return r ? -101 : 0;
}
/* Packets lie in PBUF_POOL_SIZE places, also those whose data waits until a program reads it. When these take all of
 * them, no acknowledgement can come in any more, so nothing goes out, the programs do not read on, and everybody waits for
 * everybody. So some places stay free: what is over is dropped here, and the sender sends it again later. */
static bool too_much(const struct ip_hdr *i, const struct tcp_hdr *t, const struct pbuf *p)
{
	int all = 0, own = 0, k; if (lwip_ntohs(IPH_LEN(i)) <= IPH_HL_BYTES(i) + TCPH_HDRLEN_BYTES(t)) return false;	/* no data: it does not stay */
	#define HELD(P, Q) do { k = (Q) ? pbuf_clen(Q) : 0; all += k; if ((P) && (P)->remote_port == lwip_ntohs(t->src) && (P)->local_port == lwip_ntohs(t->dest) && ip4_addr_get_u32(ip_2_ip4(&(P)->remote_ip)) == i->src.addr) own = k; } while (0)
	for (int j = 0; j < NSLOT; j++) HELD(conn[j].pcb, conn[j].q);
	for (int j = 0; j < NWEB; j++) HELD(web[j].pcb, web[j].q);
	return all >= (own ? PBUF_POOL_SIZE - 5 : PBUF_POOL_SIZE - 3);	/* who has nothing waiting comes first */
}
/* The firewall: may a connection from there to this port begin? */
static bool shut(uint32_t ip, uint32_t port)
{
	uint32_t n = mbx->rules; if (n > NRULE) return true;
	for (const struct rule *r = mbx->rule; n--; r++) if ((!r->port || r->port == port) && !((ip ^ r->net) & (r->bits ? lwip_htonl(~0u << (32 - r->bits)) : 0))) return !r->allow;
	return false;
}
/* Looks at every packet that arrives. It takes what the firewall keeps out, what there is no room for, and the first one of a new SSH connection, from an address with
 * three others that have not logged in (it asks again a second later), or that has to wait and was told so a moment ago: answering each of a hundred attempts would leave no connection to others. */
int net_ip4_input(struct pbuf *p, struct netif *n)
{
	const struct ip_hdr *i = p->payload; const struct icmp_echo_hdr *h = (const void *)((const uint8_t *)i + IPH_HL_BYTES(i));
	if (echo.sent && p->len >= IP_HLEN + sizeof *h && IPH_PROTO(i) == IP_PROTO_ICMP && h->type == ICMP_ER && h->id == 0x4c50 && h->seqno == echo.seq) echo.took = time_us_32() - echo.sent, echo.ttl = IPH_TTL(i), echo.sent = 0;
	const struct tcp_hdr *t = (const void *)h;
	if (IPH_PROTO(i) != IP_PROTO_TCP || p->len < IPH_HL_BYTES(i) + TCP_HLEN) return 0;
	if ((TCPH_FLAGS(t) & (TCP_SYN | TCP_ACK)) == TCP_SYN && shut(i->src.addr, lwip_ntohs(t->dest))) { mbx->turned++; pbuf_free(p); return 1; }
	if (too_much(i, t, p)) { pbuf_free(p); return 1; }
	if (t->dest == PP_HTONS(22) && (TCPH_FLAGS(t) & (TCP_SYN | TCP_ACK)) == TCP_SYN && (strangers(i->src.addr) > 2 || (ssh_ms() - told < 3000 && (locked(i->src.addr) || crowd(i->src.addr))))) { pbuf_free(p); return 1; }
	return 0;
}

/* ---- requests from Linux programs ---- */
static void hex(char *o, const uint8_t *d, int n) { while (n--) o += sprintf(o, "%02x", *d++); }
static bool unhex(uint8_t *o, const char *s, int n)
{ for (; n--; s += 2) { unsigned v = 0; for (int i = 0; i < 2; i++) { int c = s[i] | 32; if (c >= '0' && c <= '9') v = v * 16 + c - '0'; else if (c >= 'a' && c <= 'f') v = v * 16 + c - 'a' + 10; else return false; } *o++ = v; } return true; }

/* scope CHANNEL RATE ADDRESS: the ADC fills 2048 half-words at an even pace */
#define SCOPE_N 2048
#define SCOPE_DMA 15
static int scope(const char *q)
{
	char *e; uint32_t a[3];
	for (int i = 0; i < 3; i++, q = e) a[i] = strtoul(q, &e, 10);
	if (a[0] > 2 || a[1] < 733 || a[1] > 500000 || a[2] & 1 || a[2] < SRAM_BASE || a[2] + 2 * SCOPE_N > CORE1_RAM) return -22;
	dma_channel_abort(SCOPE_DMA);
	adc_run(false); adc_fifo_drain();
	hw_set_bits(&adc_hw->cs, ADC_CS_EN_BITS | ADC_CS_TS_EN_BITS); adc_select_input(a[0]);
	adc_fifo_setup(true, true, 1, false, false); adc_hw->div = (uint32_t)((48000000ull * 256 / a[1]) - 256);
	dma_channel_config c = dma_channel_get_default_config(SCOPE_DMA);
	channel_config_set_transfer_data_size(&c, DMA_SIZE_16); channel_config_set_read_increment(&c, false); channel_config_set_write_increment(&c, true); channel_config_set_dreq(&c, DREQ_ADC);
	dma_channel_configure(SCOPE_DMA, &c, (void *)a[2], &adc_hw->fifo, SCOPE_N, true);
	adc_run(true); return 0;
}
int net_request(const char *q, char *r, unsigned max)
{
	uint8_t seed[32]; int ret;
	if (!strncmp(q, "led ", 4)) { static bool lit; lit = q[4] == 't' ? !lit : q[4] == '1'; return (ret = radio_on()) ? ret : led(lit); }
	if (!strncmp(q, "join\n", 5)) {		/* join \n ssid \n password */
		const char *s = q + 5, *p = strchr(s, '\n');
		if (!p || p == s || p - s > 32 + (*s == 1) || strlen(p + 1) > 63) return -22;
		if ((ret = radio_on())) return ret;
		attempt(want_wifi);
		if (services && (*s == 1) != own) mdns_off(), services = false;
		if ((own = *s == 1)) s++;	/* a name that begins so is that of a network to make */
		memset(wifi_ssid, 0, sizeof wifi_ssid); memcpy(wifi_ssid, s, p - s); strcpy(wifi_pass, p + 1);
		want_wifi = true; sae = false; failures = refusal = 0; ssh_listen(); return 0;
	}
	if (!strncmp(q, "country ", 8)) { country = CYW43_COUNTRY(q[8] & ~32, q[9] & ~32, 0); return 0; }
	if (!strcmp(q, "leave")) { if (want_wifi) want_wifi = due = false, leave(); return 0; }
	if (!strcmp(q, "scan")) return (ret = radio_on()) ? ret : scan(r, max, true);
	if (!strcmp(q, "scanned")) return radio ? scan(r, max, false) : -19;
	if (!strcmp(q, "net")) {
		static const char *const st[] = { "wrong password", "network not found", "failed", "down", "joining", "getting an address", "connected" };
		int s = want_wifi && radio ? link_state() : 9, n = 0;
		if (s <= CYW43_LINK_JOIN) s = due || refused() ? CYW43_LINK_JOIN : refusal ? refusal : s;
		if (s == 9) { snprintf(r, max, "Wi-Fi: off\n"); return 0; }
		if (own && s == CYW43_LINK_UP) { r += snprintf(r, max, "Wi-Fi: %s, the board's own network, connected\naddress: %s\n", wifi_ssid, ip4addr_ntoa(netif_ip4_addr(nif))); }
		else r += snprintf(r, max, "Wi-Fi: %s, %s\n", wifi_ssid, s >= -3 && s <= 3 ? st[s + 3] : "?");
		if (s == CYW43_LINK_UP && !own) {
			r += sprintf(r, "signal: %d dBm\n", rssi());
			r += sprintf(r, "address: %s\n", ip4addr_ntoa(netif_ip4_addr(nif)));
			r += sprintf(r, "gateway: %s\n", ip4addr_ntoa(netif_ip4_gw(nif)));
		}
		for (int i = 0; i < NSLOT; i++) n += conn[i].s && conn[i].kind == SSH;
		r += sprintf(r, listening ? "ssh: ssh root@%s.local\n" : have_pw || login_keys ? "ssh: waiting\n" : "ssh: off, set a password with passwd\n", host);
		r += sprintf(r, web_pcb ? have_web ? "web: http://%s.local, with a password\n" : "web: http://%s.local\n" : "web: off, web on starts it\n", host);
		sprintf(r, "sessions: %d of %d\n", n, NSSH);
		return 0;
	}
	if (!strcmp(q, "ifcfg")) {
		bool up = radio && link_state() == CYW43_LINK_UP; const uint8_t *m;
		if (!radio) { strcpy(r, "off"); return 0; }
		r += sprintf(r, "%s %s", up ? "up" : "down", ip4addr_ntoa(netif_ip4_addr(nif))); r += sprintf(r, " %s", ip4addr_ntoa(netif_ip4_netmask(nif)));
		r += sprintf(r, " %s", ip4addr_ntoa(netif_ip4_gw(nif))); r += sprintf(r, " %s", ipaddr_ntoa(dns_getserver(0))); m = nif->hwaddr;
		sprintf(r, " %02x:%02x:%02x:%02x:%02x:%02x %d %s", m[0], m[1], m[2], m[3], m[4], m[5], up && !own ? rssi() : 0, wifi_ssid); return 0;
	}
	if (!strncmp(q, "host ", 5)) {
		if (strlen(q + 5) >= sizeof host) return -22;
		if (services) mdns_off();
		strcpy(host, q + 5);
		if (services) mdns_on(nif, host);
		return 0;
	}
	if (!strncmp(q, "look ", 5)) {
		ip_addr_t ip; if (!lwip_up || link_state() != CYW43_LINK_UP) return -101;
		looked = 1; err_t e = dns_gethostbyname(q + 5, &ip, look_done, NULL);
		if (e == ERR_OK) look_done(NULL, &ip, NULL); else if (e != ERR_INPROGRESS) looked = 0;
		return 0;
	}
	if (!strcmp(q, "looked")) { strcpy(r, looked == 1 ? "busy" : looked ? ip4addr_ntoa(&look_ip) : "-"); return 0; }
	if (!strncmp(q, "ping ", 5)) return echo_send(q + 5);
	if (!strcmp(q, "pinged")) { if (echo.sent) strcpy(r, "-"); else sprintf(r, "%lu %u", (unsigned long)echo.took, echo.ttl); return 0; }
	if (!strncmp(q, "udp ", 4)) return udp_ask(q + 4, q + sizeof mbx->req);
	if (!strcmp(q, "udpgot")) {		/* in hexadecimal, for the way back is text */
		uint8_t b[256]; if (!udp_in) return 0;
		hex(r, b, pbuf_copy_partial(udp_in, b, sizeof b, 0)); pbuf_free(udp_in); udp_in = NULL; return 0;
	}
	if (!strcmp(q, "udpend")) { if (udp_in) pbuf_free(udp_in), udp_in = NULL; if (udp_out) udp_remove(udp_out), udp_out = NULL; return 0; }
	if (!strncmp(q, "dial ", 5)) return out_dial(q + 5, r);
	if (!strncmp(q, "accept ", 7)) return in_accept(q + 7, r);
	if (!strncmp(q, "tun ", 4)) return tun_open(q + 4, r);
#if !NETSIM
	if (!strcmp(q, "hci")) return hci_open(r);
#endif
	if (!strncmp(q, "line ", 5)) {		/* state of a call; the first question lets the data through */
		int i = q[5] - '1'; if (i < 0 || i >= NSLOT || conn[i].kind != OUT || !conn[i].s) return -9;
		struct conn *c = &conn[i]; struct port *p = &mbx->port[1 + i]; c->ready = true;
		strcpy(r, !c->peer_gone ? c->s->started ? "open" : "calling" : !c->s->started ? "failed" : c->q || p->in_w != p->in_r ? "open" : "closed"); return 0;
	}
	if (!strncmp(q, "web ", 4)) return (ret = radio_on()) ? ret : web_listen(q[4] == '1');
	if (!strncmp(q, "scope ", 6)) return scope(q + 6);
	if (!strcmp(q, "scoped")) { if (dma_channel_is_busy(SCOPE_DMA)) strcpy(r, "busy"); else adc_run(false), strcpy(r, "done"); return 0; }
	if (!strcmp(q, "newkey")) { ssh_rand(seed, 32); hex(r, seed, 32); crypto_wipe(seed, 32); return 0; }
	if (!strncmp(q, "key ", 4)) {
		if (strlen(q) < 68 || !unhex(seed, q + 4, 32)) return -22;
		crypto_ed25519_key_pair(ssh_host_key, ssh_host_pub, seed); have_key = true; ssh_listen(); return 0;
	}
	if (!strncmp(q, "passwd ", 7)) {
		if (strlen(q + 7) < 6) return -22;
		ssh_rand(pw_salt, 16); pw_hash(pw_want, q + 7, strlen(q + 7), pw_salt); have_pw = true;
		hex(r, pw_salt, 16); hex(r + 32, pw_want, 32); ssh_listen(); return 0;
	}
	if (!strncmp(q, "pwhash ", 7)) {
		if (strlen(q) < 103 || !unhex(pw_salt, q + 7, 16) || !unhex(pw_want, q + 39, 32)) return -22;
		have_pw = true; ssh_listen(); return 0;
	}
	if (!strncmp(q, "webpw ", 6)) {
		if (strlen(q + 6) < 6) return -22;
		uint8_t h[32]; ssh_rand(web_salt, 16); pw_hash(h, q + 6, strlen(q + 6), web_salt); memcpy(web_want, h, 16); ssh_rand(web_seen, 16); have_web = true;
		hex(r, web_salt, 16); hex(r + 32, web_want, 16); return 0;
	}
	if (!strncmp(q, "webhash ", 8)) { if (strlen(q) < 72 || !unhex(web_salt, q + 8, 16) || !unhex(web_want, q + 40, 16)) return -22; ssh_rand(web_seen, 16); have_web = true; return 0; }
	if (!strcmp(q, "webopen")) { have_web = false; return 0; }
	if (!strcmp(q, "nopw")) { if (!login_keys) return -1; have_pw = false; crypto_wipe(pw_want, 32); return 0; }
	if (!strncmp(q, "sshkey ", 7)) {		/* sshkey SLOT [64 hex digits] */
		int i = q[7] - '0'; if (i < 0 || i > 3) return -22;
		login_keys &= ~(1 << i); if (!q[8]) return 0;
		if (strlen(q) < 73 || !unhex(login_key[i], q + 9, 32)) return -22;
		login_only = (login_only & ~(1 << i)) | (q[73] == '!') << i; login_keys |= 1 << i; ssh_listen(); return 0;
	}
	return -22;
}
