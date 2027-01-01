/* tailscale: the board in your tailnet, without an open port and without a server of your own. An unofficial, small client of its own, written
 * from what Tailscale publishes; not made or checked by Tailscale Inc.
 *   tailscale up [--login-server URL] [--authkey KEY] [--hostname NAME]      joins; says which page to open
 *   tailscale status | ip | down | logout
 * It answers under its 100.x address: SSH, the web page, and servers of your own. What may come in is what the access rules of your tailnet
 * allow. `tailscale run` is the program itself; init keeps it going (/etc/init.d/tailscale).
 *
 * How: the account side (control.h) speaks Noise and HTTP/2 to the server and reads who else is there; wg.h is WireGuard; packets go
 * through the relay that is nearest (DERP), and directly as soon as both sides have found a way (disco). Core 1 gives the network
 * interface and the UDP port (`tun`, boot/net.c). HOST: the same program on a computer, for the tests. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <time.h>
#include <stdarg.h>
#include <sys/stat.h>
#ifdef HOST
#include "../../boot/crypto/monocypher.h"
#include "host.h"
#else
#include "../../boot/crypto/monocypher.c"	/* one file, as packages are made */
#define MONO
typedef unsigned short u16;
#include <net.h>
#include <pico.h>
#include "board.h"
#endif
#include "keys.h"
#include "json.h"
#include "wg.h"
#define PORT 41641
#define CAPVER 113			/* what of Tailscale's protocol this client knows */
#define NPEER 64
#define NREG 48
#define NRULE 96
#define NWG 8
static const char *dir = DIR_;		/* state, settings */
struct peer { u32 id, ip, last, via_at, ok_at, ask_at, ping_at; u32 cip[4], dip; u16 cport[4], dport, derp; u8 key[32], disco[32], box[32], tx[12], online, has_box, via, used; char name[28]; struct wg *w; };	/* c: where it says it can be reached, d: where it answered (ok_at: when) */
struct region { u16 id, port, stun; u32 ip; char host[40]; };
static struct peer *peer; static struct region reg[NREG]; static int nreg, home, want_home;
static struct wg *wgs[NWG];
static u8 disco_s[32], disco_p[32], mach_s[32], mach_p[32];
static u32 my_ip, pub_ip; static u16 pub_port; static char my_name[64], why[120] = "starting", url[160], server[100] = "https://controlplane.tailscale.com", authkey[100], hostname[32];
static u32 t0_; static u32 now(void) { return millis_() / 1000 + 1; }
static int verbose, changed = 1, approved;
static void note(const char *f, ...) { va_list a; if (!verbose) return; va_start(a, f); vprintf(f, a); va_end(a); putchar('\n'); fflush(stdout); }
static void noise(void *d, u32 n) { u8 b[96], *o = d; static u32 count; while (n) { u32 k = n < 32 ? n : 32; random_(b); le32(b + 88, count++); hash2(b, b, 96, "", 0); memcpy(o, b, k); o += k; n -= k; } crypto_wipe(b, 96); }
static void hex(char *o, const u8 *d, int n) { while (n--) o += sprintf(o, "%02x", *d++); }
static int unhex(u8 *o, const char *s, int n) { for (; n--; s += 2) { int i, v = 0; for (i = 0; i < 2; i++) { int c = s[i] | 32; if (c >= '0' && c <= '9') c -= '0'; else if (c >= 'a' && c <= 'f') c -= 87; else return -1; v = v << 4 | c; } *o++ = v; } return 0; }
static u32 dotted(const char *s, const char **e) { u32 v = 0; int i; for (i = 0; i < 4; i++) { char *q; u32 x = strtoul(s, &q, 10); if (q == s || x > 255 || (i < 3 && *q != '.')) return 0; v |= x << 8 * i; s = q + (i < 3); } if (e) *e = s; return v; }	/* the first number is the low byte, as it lies in a packet */
static const char *ips(u32 a) { static char b[2][16]; static int i; i ^= 1; sprintf(b[i], "%d.%d.%d.%d", a & 255, a >> 8 & 255, a >> 16 & 255, a >> 24); return b[i]; }
static char *path(const char *n) { static char b[100]; snprintf(b, sizeof b, "%s/%s", dir, n); return b; }
static int keep(const char *name, const void *d, int n) { char a[110]; int fd; snprintf(a, sizeof a, "%s.new", path(name)); fd = open(a, O_WRONLY | O_CREAT | O_TRUNC, 0600); if (fd < 0) return -1; n = write(fd, d, n) != n; close(fd); return n ? -1 : rename(a, path(name)); }
static int fetch_(const char *name, void *d, int n) { int fd = open(path(name), O_RDONLY, 0); if (fd < 0) return -1; n = read(fd, d, n); close(fd); return n; }

/* ---- who is there ---- */
static struct peer *by_key(const u8 *k) { int i; for (i = 0; i < NPEER; i++) if (peer[i].used && !memcmp(peer[i].key, k, 32)) return &peer[i]; return NULL; }
static struct peer *by_ip(u32 ip) { int i; for (i = 0; i < NPEER; i++) if (peer[i].used && peer[i].ip == ip) return &peer[i]; return NULL; }
static struct peer *by_id(u32 id) { int i; for (i = 0; i < NPEER; i++) if (peer[i].used && peer[i].id == id) return &peer[i]; return NULL; }
static struct peer *by_disco(const u8 *k) { int i; for (i = 0; i < NPEER; i++) if (peer[i].used && !memcmp(peer[i].disco, k, 32)) return &peer[i]; return NULL; }
static struct peer *by_idx(u32 x, struct wg **w) { int i, j; for (i = 0; i < NPEER; i++) if (peer[i].used && (*w = peer[i].w)) { if ((*w)->asked && (*w)->idx == x) return &peer[i]; for (j = 0; j < 3; j++) if ((*w)->k[j].ok && (*w)->k[j].ours == x) return &peer[i]; } return NULL; }
static struct wg *room_for(struct peer *p)	/* keys and the like, for the ones that talk; who has been quiet for longest gives his away */
{
	int i, k = 0; struct peer *o = NULL; struct wg *w; if (p->w) return p->w; for (i = 0; i < NPEER; i++) if (peer[i].used && peer[i].w) { k++; if (!o || peer[i].last < o->last) o = &peer[i]; }
	if (k < NWG) { if (!(w = calloc(1, sizeof *w))) return NULL; } else { if (now() - o->last < 120) return NULL; w = o->w; o->w = NULL; memset(w, 0, sizeof *w); }
	p->last = now(); return p->w = w;
}
static void forget(struct peer *p) { if (p->w) crypto_wipe(p->w, sizeof *p->w), free(p->w); memset(p, 0, sizeof *p); changed = 1; }

static const u8 *psk(struct peer *p) { static const u8 z[32]; (void)p; return z; }

/* ---- what may come in: the access rules of the tailnet ---- */
static struct row { u32 net, mask; u16 lo, hi; u8 rule, dst, proto; } row[NRULE], row_new[NRULE]; static int nrow, nrow_new, ruled, over;
static struct { u32 ip; u16 theirs, mine; u32 at; } asked[12];	/* datagrams that went out from here: answers to them are welcome */
static int allowed(u32 src, int proto, u32 port)
{
	int i, k; for (i = 0; i < nrow; i++) if (!row[i].dst && !((src ^ row[i].net) & row[i].mask)) for (k = 0; k < nrow; k++) if (row[k].rule == row[i].rule && row[k].dst && !((my_ip ^ row[k].net) & row[k].mask) && (!row[k].proto || row[k].proto == proto) && (proto == 1 || (port >= row[k].lo && port <= row[k].hi))) return 1;
	return 0;
}
static int welcome(const u8 *d, u32 n)	/* an IP packet from a partner */
{
	u32 h = (d[0] & 15) * 4, src = get32(d + 12), sp, dp, i; const u8 *t = d + h; if (n < h + 8 || h < 20) return 0; if ((d[6] & 0x3f) || d[7]) return 0;	/* pieces of packets: nobody here puts them together */
	sp = t[0] << 8 | t[1]; dp = t[2] << 8 | t[3];
	if (d[9] == 1) return t[0] == 0 || t[0] == 3 || t[0] == 11 || (t[0] == 8 && allowed(src, 1, 0));
	if (d[9] == 6) return n >= h + 20 && ((t[13] & 0x12) != 2 || allowed(src, 6, dp));
	if (d[9] == 17) { for (i = 0; i < 12; i++) if (asked[i].ip == src && asked[i].theirs == sp && asked[i].mine == dp && now() - asked[i].at < 120) return 1; return allowed(src, 17, dp); }
	return 0;
}
static void said(const u8 *d, u32 n) { u32 h = (d[0] & 15) * 4, i, k = 0; const u8 *t = d + h; u16 a, b; if (d[9] != 17 || n < h + 8) return; a = t[2] << 8 | t[3]; b = t[0] << 8 | t[1]; for (i = 0; i < 12; i++) { if (asked[i].ip == get32(d + 16) && asked[i].theirs == a && asked[i].mine == b) { k = i; break; } if (asked[i].at < asked[k].at) k = i; } asked[k].ip = get32(d + 16); asked[k].theirs = a; asked[k].mine = b; asked[k].at = now(); }

/* ---- ways to them ---- */
static int tun = -1;
static void tun_put(int kind, const void *head, u32 hn, const void *d, u32 n) { static u8 b[1560]; u32 l = hn + n; if (tun < 0 || l > 1500) return; b[0] = l; b[1] = l >> 8; b[2] = kind; b[3] = 0; memcpy(b + 4, head, hn); memcpy(b + 4 + hn, d, n); tun_write(tun, b, l + 4); }
static void udp_to(u32 ip, u32 port, const void *d, u32 n) { u8 h[6]; if (!ip || !port) return; le32(h, ip); h[4] = port; h[5] = port >> 8; tun_put(1, h, 6, d, n); }
static void packet(u8 *d, u32 n, u32 ip, u32 port, struct peer *via);
#include "derp.h"
static void outside(struct peer *p, const u8 *d, u32 n)
{
	if (p->dip && now() - p->ok_at < 15) { udp_to(p->dip, p->dport, d, n); return; } derp_to(p, d, n);
}
static void inside(struct peer *p, u8 *d, u32 n)	/* deciphered */
{
	u32 l; p->last = now(); if (n < 20 || d[0] >> 4 != 4) return; l = d[2] << 8 | d[3]; if (l > n || l < 20 || get32(d + 12) != p->ip || get32(d + 16) != my_ip) return;
	if (!welcome(d, l)) { note("kept out: %s, protocol %d, port %d", ips(p->ip), d[9], d[(d[0] & 15) * 4 + 2] << 8 | d[(d[0] & 15) * 4 + 3]); return; } tun_put(0, "", 0, d, l);
}
static void leaves(u8 *d, u32 n)	/* a packet from here into the tailnet */
{ struct peer *p; if (n < 20 || d[0] >> 4 != 4 || !(p = by_ip(get32(d + 16)))) return; said(d, n); p->last = now(); wg_send(p, p->key, d, n); }
/* disco: who can hear whom directly? "TS", a speech balloon, their key, a nonce, and a message in a box */
static const u8 MAGIC[6] = { 0x54, 0x53, 0xf0, 0x9f, 0x92, 0xac };
static void disco_send(struct peer *p, u32 ip, u32 port, const u8 *m, u32 n)	/* ip 0: through the relay */
{
	static u8 b[62 + 16 + 200]; int i; for (i = 0; i < 32 && !p->disco[i]; i++) ; if (i == 32) return; if (!p->has_box) box_key(p->box, disco_s, p->disco), p->has_box = 1;
	memcpy(b, MAGIC, 6); memcpy(b + 6, disco_p, 32); noise(b + 38, 24); box_seal(p->box, b + 38, b + 62, m, n); if (ip) udp_to(ip, port, b, 78 + n); else derp_to(p, b, 78 + n);
}
static void ping(struct peer *p, u32 ip, u32 port) { u8 m[46] = { 1, 0 }; if (!ip) return; if (now() != p->ping_at) noise(p->tx, 12), p->ping_at = now(); memcpy(m + 2, p->tx, 12); memcpy(m + 14, me_p, 32); disco_send(p, ip, port, m, 46); }
static void candidate(struct peer *p, u32 ip, u32 port) { int i; if (!ip || !port) return; for (i = 0; i < 4; i++) if (p->cip[i] == ip && p->cport[i] == port) return; for (i = 3; i; i--) p->cip[i] = p->cip[i - 1], p->cport[i] = p->cport[i - 1]; p->cip[0] = ip; p->cport[0] = port; }
static void call_me(struct peer *p)	/* asks them through the relay to try our addresses, and tries theirs: both at once opens the routers in between */
{
	u8 m[38] = { 3, 0 }; int n = 2, i; u32 a = local_ip(); u32 v[2] = { a, pub_ip }, q[2] = { PORT, pub_port }; for (i = 0; i < 2; i++) if (v[i]) { memset(m + n, 0, 10); m[n + 10] = m[n + 11] = 255; le32(m + n + 12, v[i]); m[n + 16] = q[i] >> 8; m[n + 17] = q[i]; n += 18; }
	disco_send(p, 0, 0, m, n); for (i = 0; i < 4; i++) ping(p, p->cip[i], p->cport[i]);
}
static void disco_came(u8 *d, u32 n, u32 ip, u32 port)	/* ip 0: through the relay */
{
	struct peer *p = by_disco(d + 6); u8 *m = d + 62; u32 k; if (!p || n < 62 + 18) return; if (!p->has_box) box_key(p->box, disco_s, p->disco), p->has_box = 1; if (box_open(p->box, d + 38, m, n - 62)) return; n -= 78;
	if (m[0] == 1 && n >= 14) { u8 r[32] = { 2, 0 }; if (n >= 46 && memcmp(m + 14, p->key, 32)) return; memcpy(r + 2, m + 2, 12); r[24] = r[25] = 255; le32(r + 26, ip ? ip : 0x2803037f); r[30] = port >> 8; r[31] = port; disco_send(p, ip, port, r, 32); if (ip) { candidate(p, ip, port); if (now() - p->ok_at > 4 || p->dip != ip || p->dport != port) ping(p, ip, port); } }
	else if (m[0] == 2 && n >= 32 && ip && !memcmp(m + 2, p->tx, 12)) { if (!p->dip) note("%s: directly, %s port %d", p->name, ips(ip), port), changed = 1; p->dip = ip; p->dport = port; p->ok_at = now(); }
	else if (m[0] == 3) for (k = 2; k + 18 <= n; k += 18) if (m[k + 10] == 255 && m[k + 11] == 255 && !get32(m + k)) { u32 a = get32(m + k + 12), q = m[k + 16] << 8 | m[k + 17]; candidate(p, a, q); ping(p, a, q); }
}
static void stun_came(const u8 *d, u32 n, u32 ip);
static void packet(u8 *d, u32 n, u32 ip, u32 port, struct peer *via)	/* something for us from outside */
{
	if (n >= 62 + 16 && !memcmp(d, MAGIC, 6)) { disco_came(d, n, ip, port); return; }
	if (ip && n >= 20 && d[0] == 1 && d[1] == 1 && getbe(d + 4) == 0x2112a442) { stun_came(d, n, ip); return; }
	if (n < 32 || d[1] || d[2] || d[3]) return; if (d[0] == 1 && n == 148) wg_answer(d, via); else if (d[0] == 2 && n == 92) wg_answered(d); else if (d[0] == 4) wg_came(d, n);
}
/* STUN, RFC 8489: a relay says from which address it hears us. The first one that answers is the nearest. */
static u8 stun_tx[12]; static u32 stun_at;
static void stun_ask(int all) { int i; u8 m[20] = { 0, 1, 0, 0, 0x21, 0x12, 0xa4, 0x42 }; noise(stun_tx, 12); memcpy(m + 8, stun_tx, 12); stun_at = now(); for (i = 0; i < nreg; i++) if ((all || reg[i].id == home) && reg[i].stun) udp_to(reg[i].ip, reg[i].stun, m, 20); }
static void stun_came(const u8 *d, u32 n, u32 ip)
{
	u32 i, l, a = 0, q = 0; int r; if (memcmp(d + 8, stun_tx, 12)) return; for (i = 20; i + 4 <= n; i += 4 + ((l + 3) & ~3u)) { l = d[i + 2] << 8 | d[i + 3]; if (d[i] == 0 && d[i + 1] == 0x20 && l >= 8 && i + 12 <= n && d[i + 5] == 1) q = (d[i + 6] << 8 | d[i + 7]) ^ 0x2112, a = get32(d + i + 8) ^ 0x42a41221; }
	if (!a) return; if (!home && !want_home) for (r = 0; r < nreg; r++) if (reg[r].ip == ip) { want_home = reg[r].id; break; } if (a != pub_ip || q != pub_port) pub_ip = a, pub_port = q, approved &= ~2, note("the world sees us at %s port %d", ips(a), q);
}
#include "control.h"

/* ---- what `tailscale status` shows ---- */
static void status(void)
{
	static char b[NPEER * 76 + 400]; int n, i; static u32 last; if (!changed || now() == last) return; changed = 0; last = now();
	n = snprintf(b, 400, "%s\n%s\n%s\n%s\n", why, url[0] ? url : "-", my_ip ? ips(my_ip) : "-", my_name[0] ? my_name : "-");
	for (i = 0; i < NPEER; i++) if (peer[i].used) { struct peer *p = &peer[i]; n += sprintf(b + n, "%-16s %-28s %-8s %s\n", ips(p->ip), p->name, p->online ? "online" : "offline", p->dip && now() - p->ok_at < 15 ? "direct" : p->last && now() - p->last < 180 ? "relay" : "-"); }
	{ int fd = open(STATUS ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd < 0) return; write(fd, b, n); close(fd); rename(STATUS ".new", STATUS); }
}
static void say_why(const char *f, ...) { char b[sizeof why]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); if (strcmp(b, why)) strcpy(why, b), changed = 1, note("%s", why); }

/* ---- the program ---- */
static void load_(void)
{
	u8 k[96]; char b[400], *p, *e; int n; if (fetch_("keys", k, 96) != 96) { noise(k, 96); keep("keys", k, 96); } memcpy(mach_s, k, 32); memcpy(me_s, k + 32, 32); memcpy(disco_s, k + 64, 32); crypto_x25519_public_key(mach_p, mach_s); crypto_x25519_public_key(me_p, me_s); crypto_x25519_public_key(disco_p, disco_s);
	if ((n = fetch_("conf", b, 399)) < 0) n = 0; b[n] = 0; for (p = b; *p; p = e) { e = p + strcspn(p, "\n"); if (*e) *e++ = 0; if (!strncmp(p, "server ", 7)) snprintf(server, sizeof server, "%s", p + 7); if (!strncmp(p, "authkey ", 8)) snprintf(authkey, sizeof authkey, "%s", p + 8); if (!strncmp(p, "hostname ", 9)) snprintf(hostname, sizeof hostname, "%s", p + 9); }
	if (!hostname[0]) own_name(hostname, sizeof hostname);
}
static void second(void)	/* once a second */
{
	int i; u32 t = now(); for (i = 0; i < NPEER; i++) { struct peer *p = &peer[i]; if (!p->used || !p->w) continue; wg_timer(p, p->w, p->key);
		if (t - p->last > 300) { crypto_wipe(p->w, sizeof *p->w); free(p->w); p->w = NULL; p->dip = 0; changed = 1; continue; } if (p->dip && t - p->ok_at >= 15) p->dip = 0, changed = 1;
		if (t - p->last < 60) { if (p->dip) { if (t - p->ping_at >= 4) ping(p, p->dip, p->dport); } else if (t - p->ask_at >= 12) p->ask_at = t, call_me(p); } }
	if (nreg && !home) { if (!stun_at) stun_ask(1); else if (want_home || t - stun_at > 2) { home = want_home ? want_home : reg[0].id; approved &= ~2; note("relay: region %d", home); derp_call(0, home); } } else if (home && t - stun_at > 24) stun_ask(0);
	derp_timer(); control_timer(); status();
}
static int serve(void)
{
	static u8 b[4096]; static u8 f[1600]; u32 fn = 0, tick = 0; signal(SIGPIPE, SIG_IGN); cert_(); load_(); if (!(peer = calloc(NPEER, sizeof *peer))) return 1; status();
	while (!clock_set()) { say_why("waiting for the network and the time"); status(); sleep(2); } say_why("connecting"); status();
	for (;;) {
		struct pollfd p[4] = { { tun, POLLIN, 0 }, { ctl_fd, POLLIN, 0 }, { derp[0].in, POLLIN, 0 }, { derp[1].in, POLLIN, 0 } }; int n, i; if (my_ip && tun < 0) { tun = tun_open(my_ip, PORT); if (tun < 0) say_why("no network interface; is another tailscale running?"); changed = 1; }
		p[0].fd = tun; poll(p, 4, 1000);
		if (tun >= 0 && p[0].revents) {
			if ((n = read(tun, b, sizeof b)) <= 0) { if (n == 0 || (p[0].revents & POLLHUP)) { close(tun); tun = -1; say_why("the interface was lost"); } }
			for (i = 0; i < n; ) { u32 want = fn < 4 ? 4 : 4 + (f[0] | f[1] << 8), k; if (want > 1560) { fn = 0; break; } k = want - fn; if (k > (u32)(n - i)) k = n - i; memcpy(f + fn, b + i, k); fn += k; i += k; if (fn >= 4 && fn == 4u + (f[0] | f[1] << 8)) { u32 l = fn - 4; fn = 0; if (f[2] == 0) leaves(f + 4, l); else if (l > 6) packet(f + 10, l - 6, get32(f + 4), f[8] | f[9] << 8, NULL); } }
		}
		if (p[1].revents && ctl_fd >= 0) control_read(); for (i = 0; i < 2; i++) if (p[2 + i].revents && derp[i].in >= 0) derp_read(i);
		if (now() != tick) tick = now(), second();
	}
}
static int shown(char *b, int n, char **l)	/* the status file in lines */
{ int fd = open(STATUS, O_RDONLY, 0), i; if (fd < 0) return -1; n = read(fd, b, n - 1); close(fd); if (n <= 0) return -1; b[n] = 0; for (i = 0; i < 4; i++) { l[i] = b; b += strcspn(b, "\n"); if (*b) *b++ = 0; } l[4] = b; return 0; }
int main(int c, char **v)
{
	static char b[6000]; char *l[5]; const char *k = c > 1 ? v[1] : "status"; int i;
	if (!strcmp(k, "run")) { verbose = c > 2; return serve(); }
	if (!strcmp(k, "up")) {
		char o[400]; int n = 0, told = 0; if (geteuid_()) { fprintf(stderr, "tailscale: only root may do this\n"); return 1; } mkdir(dir, 0700); load_(); for (i = 2; i < c; i++) { char *q = strchr(v[i], '='), *x = q ? q + 1 : i + 1 < c ? v[++i] : ""; const char *w = q ? v[i] : v[i - 1]; if (strpbrk_(x) || strlen(x) > 90) { fprintf(stderr, "tailscale: what is '%s'?\n", x); return 1; }
			if (!strncmp(w, "--login-server", 14)) snprintf(server, sizeof server, "%s", x); else if (!strncmp(w, "--authkey", 9) || !strncmp(w, "--auth-key", 10)) snprintf(authkey, sizeof authkey, "%s", x); else if (!strncmp(w, "--hostname", 10)) snprintf(hostname, sizeof hostname, "%s", x); else { fprintf(stderr, "usage: tailscale up [--login-server URL] [--authkey KEY] [--hostname NAME]\n"); return 1; } }
		n = snprintf(o, sizeof o, "server %s\nhostname %s\n", server, hostname); if (authkey[0]) n += snprintf(o + n, sizeof o - n, "authkey %s\n", authkey); if (keep("conf", o, n)) { perror(dir); return 1; }
		unlink(STATUS); if (service_up()) return 1;
		for (i = 0; i < 900; i++) { char was[120]; sleep(1); if (shown(b, sizeof b, l)) continue; if (l[1][0] != '-' && !told) printf("\nTo let this board into your tailnet, open:\n\n	%s\n\n", l[1]), fflush(stdout), told = 1; if (!strcmp(l[0], "running")) { printf("The board is %s, %s\nssh root@%s, from every computer of your tailnet\n", l[2], l[3], l[2]); return 0; } if (strcmp(was, l[0]) && !told && i > 3) printf("%s ..\n", l[0]), fflush(stdout); snprintf(was, sizeof was, "%s", l[0]); }
		fprintf(stderr, "tailscale: not yet; it goes on trying: tailscale status\n"); return 1;
	}
	if (!strcmp(k, "down") || !strcmp(k, "logout")) { if (geteuid_()) { fprintf(stderr, "tailscale: only root may do this\n"); return 1; } service_down(); unlink(STATUS); if (k[0] == 'l') { unlink(path("keys")); unlink(path("conf")); printf("The keys of this board are gone. Remove it in the admin console, too: Machines.\n"); } return 0; }
	if (!strcmp(k, "status") || !strcmp(k, "ip")) { if (shown(b, sizeof b, l)) { fprintf(stderr, "tailscale: not running; tailscale up\n"); return 1; } if (k[0] == 'i') { puts(l[2]); return l[2][0] == '-'; } printf("%-16s %-28s this board, %s\n%s", l[2], l[3], l[0], l[4]); if (l[1][0] != '-') printf("To let it in, open: %s\n", l[1]); return 0; }
	fprintf(stderr, "usage: tailscale up | status | ip | down | logout\n"); return 1;
}
