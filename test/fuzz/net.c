/* Core 1's network side as a whole (boot/net.c, ssh.c, ap.c and the real lwIP), against frames, connections and requests made at random.
 * The other half of the board, Linux, is played by linux_() below: it lends pages, runs "commands" and takes part in calls. See run.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include "../../boot/net.c"
struct stubs stubs; uint64_t clock_us = 5000000; static uint32_t seed_ = 7; static int bad, scarce;
uint32_t sys_now(void) { return clock_us / 1000; } uint32_t get_rand_32(void) { seed_ = seed_ * 1103515245 + 12345; return seed_ >> 8 | seed_ << 24; }
void *fz_malloc(size_t n) { return scarce && get_rand_32() % 8 == 0 ? NULL : malloc(n); } void *fz_calloc(size_t a, size_t b) { return calloc(a, b); }
static void ok(const char *what, int good) { fprintf(stderr, "%s %s\n", good ? "ok   " : "FAIL ", what); bad |= !good; }
#define BOARD 0x3900070a	/* 10.7.0.57 */
/* ---- the other end ---- */
static struct peer { uint16_t me, to; uint32_t seq, ack; bool on; uint32_t from; int got; char last[600]; } peer[6]; static struct { uint16_t port, id; } asked; static int offers; static char dns_name[80];
static uint8_t frame[1600];
static void deliver(int n) { sim_rx.len = 0; memcpy((void *)sim_rx.d, frame, n); sim_rx.len = n; }
static void push(int n);
static void ip(int proto, uint32_t src, uint32_t dst, int n)	/* a head in front of n bytes at frame + 34 */
{ static const uint8_t mac[14] = { 2, 0x50, 0x4c, 1, 2, 3, 2, 9, 9, 9, 9, 9, 8, 0 }; uint8_t *i = frame + 14; memcpy(frame, mac, 14); memset(i, 0, 20); i[0] = 0x45; i[2] = (n + 20) >> 8; i[3] = n + 20; i[8] = 64; i[9] = proto; memcpy(i + 12, &src, 4); memcpy(i + 16, &dst, 4); push(n + 34); }
static void tcp(struct peer *p, int flags, const void *d, int n)
{
	uint8_t *t = frame + 34; uint32_t s = lwip_htonl(p->seq), a = lwip_htonl(p->ack); t[0] = p->me >> 8; t[1] = p->me; t[2] = p->to >> 8; t[3] = p->to; memcpy(t + 4, &s, 4); memcpy(t + 8, &a, 4); t[12] = 0x50; t[13] = flags; t[14] = 0x20; t[15] = 0; memset(t + 16, 0, 4); memcpy(t + 20, d, n);
	p->seq += n + !!(flags & 3); ip(6, p->from, BOARD, 20 + n);
}
static void udp(int from, int to, const void *d, int n) { uint8_t *u = frame + 34; u[0] = from >> 8; u[1] = from; u[2] = to >> 8; u[3] = to; u[4] = (n + 8) >> 8; u[5] = n + 8; u[6] = u[7] = 0; memmove(u + 8, d, n); ip(17, 0x0100070a, BOARD, n + 8); }
static void drain(void)	/* what the board has sent */
{
	const uint8_t *f = (void *)sim_tx.d, *t = f + 34; int n = sim_tx.len, l; if (!n) return; sim_tx.len = 0; if (n < 34 || f[12] != 8 || f[13]) return;
	l = (f[16] << 8 | f[17]) - 20;
	if (f[23] == 6) for (int i = 0; i < 6; i++) if (peer[i].on && peer[i].me == (t[2] << 8 | t[3]) && peer[i].to == (t[0] << 8 | t[1])) { struct peer *p = &peer[i]; int h = (t[12] >> 4) * 4; if (t[13] & 4) { p->on = false; return; } p->ack = lwip_ntohl(*(uint32_t *)(t + 4)) + l - h + !!(t[13] & 3); if (l > h) { p->got += l - h; memcpy(p->last, t + h, MIN(l - h, 599)); p->last[MIN(l - h, 599)] = 0; } }
	if (f[23] == 6 && (t[13] & 18) == 2) { struct peer *p = &peer[5]; memset(p, 0, sizeof *p); p->on = true; p->me = t[2] << 8 | t[3]; p->to = t[0] << 8 | t[1]; memcpy(&p->from, f + 30, 4); p->ack = lwip_ntohl(*(uint32_t *)(t + 4)) + 1; p->seq = 1000; }	/* it calls somebody */
	if (f[23] == 17 && t[3] == 53) { asked.port = t[0] << 8 | t[1]; asked.id = t[8] << 8 | t[9]; snprintf(dns_name, sizeof dns_name, "%s", t + 20); }
	if (f[23] == 17 && t[3] == 68) offers++;
}
void busy_wait_us(uint32_t n) { clock_us += n; drain(); }
/* ---- Linux ---- */
static int runs; static char ran[700];
static void linux_(int lazy)
{
	for (int i = 0; i < NSLOT; i++) {
		struct sess *e = &mbx->sess[i]; struct port *p = &mbx->port[1 + i];
		if (e->lend == LEND_BACK) free(e->mem), e->mem = NULL, e->lend = LEND_NONE; else if (e->lend == LEND_WANT) { p->in_r = p->in_w = p->out_r = p->out_w = 0; e->mem = lazy > 6 ? NULL : malloc(4096); if (e->mem) memset(e->mem, 0xa5, 4096); e->lend = e->mem ? LEND_LENT : LEND_REFUSED; }
		if (lazy < 0) continue;
		if (e->st == 1) runs++, snprintf(ran, sizeof ran, "%s", e->cmd), e->st = 2; else if (e->st == 2) { p->in_r = p->in_w; if (p->out_w - p->out_r < 200 && p->out) for (int k = 0; k < 100; k++) p->out[p->out_w++ % p->osz] = 'x'; if (p->eof || lazy > 3) e->status = 0, e->st = 3; } if (e->hup) e->hup = 0, e->st = e->st ? 3 : 0;
	}
	mbx->wake = 0;
}
void net_bell(void) { linux_(-1); }
static void turn(int n) { while (n--) { clock_us += 1000; net_poll(); drain(); linux_(0); } }
static void push(int n) { deliver(n); turn(1); }
static struct peer *call(int i, int port, uint32_t from) { static uint16_t next = 20000; struct peer *p = &peer[i]; memset(p, 0, sizeof *p); p->on = true; p->me = next++; p->to = port; p->seq = 100; p->from = from; tcp(p, 2, "", 0); if (p->on && p->ack) tcp(p, 16, "", 0); return p; }
static int ask_(const char *q, char *r) { char b[256]; snprintf(b, sizeof b, "%s", q); r[0] = 0; int e = net_request(b, r, 768); turn(1); return e; }
static void answer(uint32_t addr)	/* the name server's, to the last question */
{
	uint8_t b[200] = { asked.id >> 8, asked.id, 0x81, 0x80, 0, 1, 0, 1 }; int n = 12 + strlen(dns_name) + 1; strcpy((char *)b + 12, dns_name); b[n++] = 0; b[n++] = 1; b[n++] = 0; b[n++] = 1; memcpy(b + n, "\xc0\x0c\0\1\0\1\0\0\0\x3c\0\4", 12); memcpy(b + n + 12, &addr, 4); udp(53, asked.port, b, n + 16);
}
static void quiet(void)	/* everybody goes, so that every input finds the same board */
{ for (int i = 0; i < 6; i++) if (peer[i].on) tcp(&peer[i], 4, "", 0), peer[i].on = false; for (int i = 0; i < NSLOT; i++) mbx->port[1 + i].used = 0; for (int i = 0; i < 40; i++) clock_us += 500000, turn(1), linux_(4); memset(strike, 0, sizeof strike); told = 0; }
static char r[800];
static void cases(void)
{
	struct conn *c; struct peer *p; int i;
	p = call(0, 80, 0x0100070a); { const char *q = "GET /a?b=1 HTTP/1.1\r\nHost: pico\r\n\r\n"; tcp(p, 24, q, strlen(q)); turn(5); } ok("a request for a page", !strcmp(ran, "web GET '/a?b=1' 0"));
	quiet();
	/* a program that calls port 65536 + 7000 must not end up as a caller of the server on port 7000 */
	ask_("accept 7000", r); i = ask_("dial 10.7.0.1 72536", r); r[0] = 0; ask_("accept 7000", r); ok("a call from here is no caller", !r[0]); quiet();
	/* the answer to a question of a program that has gone meanwhile */
	ask_("dial slow.example 80", r); i = r[0] - '1'; clock_us += 11000000; turn(3); ok("an unused call gives its place back", !conn[i].s); { uint16_t id = asked.id, port = asked.port; char was[80]; strcpy(was, dns_name);
	ask_("dial bank.example 80", r); ok("the next call has the same place", r[0] - '1' == i); c = &conn[i]; asked.id = id; asked.port = port; strcpy(dns_name, was); answer(0x0906070a); turn(2); ok("and does not go where the other one wanted", !c->pcb || addr_of(c->pcb) != 0x0906070a); } quiet();
}
static void wall(void)	/* the firewall: attempts from 10.7.0.2, at the port of the page */
{
	static const struct { struct rule r[2]; unsigned n; int in; const char *what; } t[] = {
		{ { }, 0, 1, "no rules: all may come in" }, { { }, FW_SHUT, 0, "rules that could not be read: nobody" }, { { { 0, 0, 0, 0 } }, 1, 0, "deny all" }, { { { 0, 22, 0, 0 } }, 1, 1, "another port" }, { { { 0x0200070a, 80, 32, 0 } }, 1, 0, "one address" }, { { { 0x0300070a, 80, 32, 0 } }, 1, 1, "another address" },
		{ { { 0x6300070a, 80, 24, 0 } }, 1, 0, "a network" }, { { { 0x0001070a, 0, 24, 0 } }, 1, 1, "another network" }, { { { 0x0300070a, 0, 31, 0 } }, 1, 0, "31 bits" }, { { { 0x0200070a, 80, 32, 1 }, { 0, 0, 0, 0 } }, 2, 1, "the first that fits counts" }, { { { 0, 0, 0, 0 }, { 0x0200070a, 80, 32, 1 } }, 2, 0, "in this order, too" } };
	for (unsigned i = 0; i < count_of(t); i++) { char w[80]; memcpy(mbx->rule, t[i].r, sizeof t[i].r); mbx->rules = t[i].n; struct peer *p = call(0, 80, 0x0200070a); snprintf(w, sizeof w, "firewall: %s", t[i].what); ok(w, (p->ack != 0) == t[i].in); mbx->rules = 0; quiet(); }
}
int LLVMFuzzerInitialize(int *ac, char ***av)
{
	uint8_t key[32] = { 1 }; ip4_addr_t a = { BOARD }, m = { 0x00ffffff }, g = { 0x0100070a }; mmap((void *)SHM_ADDR, 0x2000, 3, 0x32, -1, 0); mmap((void *)SRAM_BASE, 0x78000, 3, 0x32, -1, 0);
	crypto_ed25519_key_pair(ssh_host_key, ssh_host_pub, key); have_key = true; memset(pw_want, 1, 32); have_pw = true; radio_on(); netif_set_addr(nif, &a, &m, &g); netif_set_link_up(nif); ap_serve(nif); dns_setserver(0, (ip_addr_t *)&g); ssh_listen(); web_listen(true); mdns_resp_init(); mdns_resp_add_netif(nif, host); want_wifi = false;
	{ static const uint8_t arp[42] = { 255, 255, 255, 255, 255, 255, 2, 9, 9, 9, 9, 9, 8, 6, 0, 1, 8, 0, 6, 4, 0, 1, 2, 9, 9, 9, 9, 9, 10, 7, 0, 1, 0, 0, 0, 0, 0, 0, 10, 7, 0, 57 }; memcpy(frame, arp, 42); push(42); memcpy(frame, arp, 42); frame[31] = 2; push(42); }
	cases(); wall(); if (bad) exit(1); return 0;
}
static void quoted(const char *cmd)	/* what reaches the shell is one command, whatever was asked for */
{ const char *e = cmd; if (strncmp(cmd, "web ", 4)) return; if (strncmp(e += 4, "GET '", 5) && strncmp(e, "POST '", 6)) abort(); e = strchr(e, '\'') + 1; while (*e && *e != '\'') if (strchr("`$\\\"\n;|<>&(){}*", *e) && *e != '&') abort(); else e++; if (*e != '\'' || e[1] != ' ' || strspn(e + 2, "0123456789") != strlen(e + 2)) abort(); }
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)	/* pieces: what, how long, bytes */
{
	size_t i = 0, l; seed_ = 7; scarce = n && d[0] & 64; ran[0] = 0;
	while (i + 2 < n) {
		int op = d[i] & 15, k = d[i] >> 4 & 3, big = d[i] >> 7; const uint8_t *b = d + i + 2; l = big ? d[i + 1] * 8 : d[i + 1]; if (l > n - i - 2) l = n - i - 2; i += 2 + l; struct peer *p = &peer[k]; char t[2300], q[60];
		if (l > 1400) l = 1400;
		switch (op) {
		case 0: if (l > 14) { memcpy(frame, b, l); frame[0] = 2; memcpy(frame + 1, "\x50\x4c\1\2\3", 5); push(l); } break;
		case 1: memcpy(frame + 34, b, l); ip(l ? b[0] : 6, 0x0100070a, BOARD, l); break;
		case 2: call(k, l && b[0] & 1 ? 22 : l && b[0] & 2 ? 7000 : 80, l > 1 && b[1] & 1 ? 0x0200070a : 0x0100070a); break;
		case 3: if (p->on) for (size_t o = 0; o < l; o += 536) tcp(p, 24, b + o, MIN(l - o, 536)); break;
		case 4: if (p->on) tcp(p, l ? b[0] & 0x3f : 1, "", 0); break;
		case 5: clock_us += (l ? b[0] : 1) * 100000; turn(3); break;
		case 6: case 7: { int z = 0; if (!p->on) p = call(k, 80, 0x0100070a); z = snprintf(t, sizeof t, op == 6 ? "GET /" : "POST /"); memcpy(t + z, b, l); z += l; if (!memchr(b, '\n', l)) z += sprintf(t + z, " HTTP/1.1\r\nHost: pico\r\nContent-Length: %d\r\n\r\n", (int)l); for (int o = 0; o < z && p->on; o += 536) tcp(p, 24, t + o, MIN(z - o, 536)); turn(2); quoted(ran); break; }
		case 8: { static const int port[] = { 53, 67, 68, 5353, 123 }; udp(1000, l ? port[b[0] % 5] : 53, b + !!l, l - !!l); break; }
		case 9: { uint8_t o[1500] = { 1, 1, 6 }; memcpy(o + 236, "\x63\x82\x53\x63", 4); memcpy(o + 240, b, MIN(l, 1200)); udp(68, 67, o, l < 60 ? 300 : 240 + MIN(l, 1200)); break; }
		case 10: { uint8_t o[1500] = { 1, 2, 1, 0, 0, 1 }; memcpy(o + 12, b, l); udp(1000, 53, o, 12 + l); break; }
		case 11: linux_(l ? b[0] & 7 : 4); turn(1); break;
		case 12: mbx->port[1 + (l ? b[0] & 7 : 0)].used = l > 1 && b[1] & 1; turn(1); break;
		case 13: { static const char *const w[] = { "accept 7000", "dial 10.7.0.1 80", "dial x.example 81", "line 1", "line 2", "line 3", "look a.b", "looked", "net", "ifcfg", "web 1", "web 0", "webopen", "ping 10.7.0.1 1", "pinged", "webhash 000102030405060708090a0b0c0d0e0f000102030405060708090a0b0c0d0e0f" }; if (l) ask_(w[b[0] & 15], r); break; }
		case 14: snprintf(q, sizeof q, "%s", l > 1 ? (char *)memcpy(t, b, l) : ""); t[MIN(l, 200)] = 0; if (strncmp(t, "scope", 5) && strncmp(t, "own", 3)) ask_(t, r); break;
		case 15: if (asked.port) answer(0x0100070a); break;
		}
	}
	quiet(); for (int j = 0; j < NSLOT; j++) if (conn[j].s) { fprintf(stderr, "place %d is not given back\n", j); abort(); }
	web_listen(true); have_web = false; return 0;
}
