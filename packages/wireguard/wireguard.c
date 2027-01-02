/* wireguard: a tunnel to a VPN, or to your own network, with the file that it gives you (wg-quick's .conf).
 *   wireguard up FILE.conf     begins, and again with every start of the board        wireguard down     ends it
 *   wireguard status           who answers, and what has gone through                 wireguard key      makes a key pair
 * With "AllowedIPs = 0.0.0.0/0" everything from the board goes through it, apart from the network it is in, so that SSH from there still works.
 * Only IPv4; one tunnel at a time (also not together with the package tailscale). `wireguard run` is the program itself. */
#include <stdio.h>
#include <sys/ioctl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <net.h>
#include <pico.h>
#include "../../boot/crypto/monocypher.c"	/* one file, as packages are made */
#define MONO
typedef unsigned short u16;
#define DIR_ "/etc/wireguard"
#define STATUS "/tmp/.wireguard"
#include "../tailscale/keys.h"
#include "../tailscale/wg.h"
#define NP 4
#define NA 6
struct peer { u8 key[32], psk[32]; u32 net[NA], mask[NA], ip, keep, in, out, last; int n; u16 port; char host[80]; struct wg *w; } peer[NP]; static int npeer;
static u32 addr, dns, bits = 32, mtu = 1420, port; static int tun = -1, full;
static u32 now(void) { return millis() / 1000 + 1; }
static void wall(void *t) { syscall(403, 0, (long)t, 0, 0, 0, 0); }
static void noise(void *d, u32 n) { u8 b[96] = { 0 }, *o = d; char h[72]; static u32 count; int i, fd = open("/dev/urandom", O_RDONLY, 0); read(fd, b, 64); close(fd); if (pico("random", h, 65) > 31) for (i = 0; i < 24; i++) b[64 + i] = h[i]; while (n) { u32 k = n < 32 ? n : 32; le32(b + 88, count++); hash2(b, b, 96, "", 0); memcpy(o, b, k); o += k; n -= k; } crypto_wipe(b, 96); }
static const u8 *psk(struct peer *p) { return p->psk; }
static struct wg *room_for(struct peer *p) { return p->w ? p->w : (p->w = calloc(1, sizeof *p->w)); }
static struct peer *by_key(const u8 *k) { int i; for (i = 0; i < npeer; i++) if (!memcmp(peer[i].key, k, 32)) return &peer[i]; return NULL; }
static struct peer *by_idx(u32 x, struct wg **w) { int i, j; for (i = 0; i < npeer; i++) if ((*w = peer[i].w)) { if ((*w)->asked && (*w)->idx == x) return &peer[i]; for (j = 0; j < 3; j++) if ((*w)->k[j].ok && (*w)->k[j].ours == x) return &peer[i]; } return NULL; }
static struct peer *way(u32 ip) { struct peer *b = NULL; u32 best = 0; int i, k, any = 0; for (i = 0; i < npeer; i++) for (k = 0; k < peer[i].n; k++) if (!((ip ^ peer[i].net[k]) & peer[i].mask[k])) { u8 m[4]; u32 v; le32(m, peer[i].mask[k]); v = getbe(m); if (!any || v > best) best = v, b = &peer[i], any = 1; } return b; }	/* the narrowest network that it is in */
static void put(int kind, const void *head, u32 hn, const void *d, u32 n) { ROOM(u8, b, 1560); u32 l = hn + n, at = 0; int k; if (tun < 0 || l > 1500) return; b[0] = l; b[1] = l >> 8; b[2] = kind; b[3] = 0; memcpy(b + 4, head, hn); memcpy(b + 4 + hn, d, n); for (l += 4; at < l; at += k) if ((k = write(tun, b + at, l - at)) <= 0) return; }
static u32 from_ip; static u16 from_port;
static void outside(struct peer *p, const u8 *d, u32 n) { u8 h[6]; if (!p->ip) return; p->out += n; le32(h, p->ip); h[4] = p->port; h[5] = p->port >> 8; put(1, h, 6, d, n); }
static void inside(struct peer *p, u8 *d, u32 n) { u32 l; p->in += n; if (n < 20 || d[0] >> 4 != 4 || (l = d[2] << 8 | d[3]) > n || l < 20 || way(get32(d + 12)) != p) return; put(0, "", 0, d, l); }	/* only from addresses that belong to this partner */
static void packet(u8 *d, u32 n, u32 ip, u16 q)
{
	struct wg *w; struct peer *p; if (n < 32 || d[1] || d[2] || d[3]) return; from_ip = ip; from_port = q;
	if (d[0] == 1 && n == 148) { u32 i, was[NP]; for (i = 0; i < NP; i++) was[i] = peer[i].w ? peer[i].w->k[2].born ^ peer[i].w->k[2].ours : 0; { u32 oi[NP]; u16 op[NP]; for (i = 0; i < NP; i++) { oi[i] = peer[i].ip; op[i] = peer[i].port; if (!peer[i].host[0]) peer[i].ip = ip, peer[i].port = q; } wg_answer(d, NULL); for (i = 0; i < NP; i++) if ((peer[i].w ? peer[i].w->k[2].born ^ peer[i].w->k[2].ours : 0) == was[i]) peer[i].ip = oi[i], peer[i].port = op[i]; } return; }	/* who has no address in the file gets the one he calls from, when the call is genuine */
	if (!(p = by_idx(get32(d + (d[0] == 2 ? 8 : 4)), &w))) return; if (d[0] == 2 && n == 92) wg_answered(d); else if (d[0] == 4) { u32 had = p->in, rx = w->rx, want = w->want; wg_came(d, n); if (p->in != had || w->rx != rx || w->want != want) p->last = now(), p->ip = ip, p->port = q; }	/* he may have moved */
	if (d[0] == 2) p->last = now();
}
/* ---- the file ---- */
static int b64key(u8 *o, const char *s) { int i, n = 0; u32 v = 0, k = 0; for (i = 0; i < 43; i++) { int c = s[i]; c = c >= 'A' && c <= 'Z' ? c - 65 : c >= 'a' && c <= 'z' ? c - 71 : c >= '0' && c <= '9' ? c + 4 : c == '+' ? 62 : c == '/' ? 63 : -1; if (c < 0) return -1; v = v << 6 | c; if ((k += 6) >= 8) k -= 8, o[n++] = v >> k; } return s[43] == '=' && n == 32 ? 0 : -1; }
static void tob64(char *o, const u8 *d) { static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; int i; for (i = 0; i < 32; i += 3) { u32 v = d[i] << 16 | (i + 1 < 32 ? d[i + 1] << 8 : 0) | (i + 2 < 32 ? d[i + 2] : 0); *o++ = T[v >> 18]; *o++ = T[v >> 12 & 63]; *o++ = T[v >> 6 & 63]; *o++ = i + 2 < 32 ? T[v & 63] : '='; } *o = 0; }
static u32 dotted(const char *s, const char **e) { u32 v = 0; int i; for (i = 0; i < 4; i++) { char *q; u32 x = strtoul(s, &q, 10); if (q == s || x > 255 || (i < 3 && *q != '.')) return 0; v |= x << 8 * i; s = q + (i < 3); } if (e) *e = s; return v; }
static int wrong(const char *l, const char *why) { fprintf(stderr, "wireguard: %s: %s\n", l, why); return 1; }
static int conf(const char *file)	/* 0: right */
{
	ROOM(char, b, 4096); char *p, *e, *v, line[60]; int fd = open(file, O_RDONLY, 0), n, in = 0, key = 0; struct peer *q = NULL; if (fd < 0) { perror(file); return 1; } n = read(fd, b, 4096 - 1); close(fd); if (n < 0) n = 0; b[n] = 0; if (n == 4096 - 1) return wrong(file, "too long");
	for (p = b; *p; p = e) {
		char *t; e = p + strcspn(p, "\n"); if (*e) *e++ = 0; p[strcspn(p, "#\r")] = 0; while (*p == ' ' || *p == '\t') p++; if (!*p) continue; snprintf(line, sizeof line, "%.40s", p); if (*p == '[') { if (!strncasecmp(p, "[interface]", 11)) in = 1; else if (!strncasecmp(p, "[peer]", 6)) { in = 2; if (npeer == NP) return wrong(file, "four partners at most"); q = &peer[npeer++]; } else return wrong(line, "what is this?"); continue; }
		if (!(v = strchr(p, '=')) || !in) return wrong(line, "what is this?"); for (t = v; t > p && (t[-1] == ' ' || t[-1] == '\t'); t--) ; *t = 0; v++; while (*v == ' ' || *v == '\t') v++; for (t = v + strlen(v); t > v && (t[-1] == ' ' || t[-1] == '\t'); ) *--t = 0; snprintf(line, sizeof line, "%.40s", p);	/* the name only: what stands behind it may be a secret */
		if (in == 1) {
			if (!strcasecmp(p, "PrivateKey")) { if (b64key(me_s, v)) return wrong(line, "this is no key"); key = 1; } else if (!strcasecmp(p, "MTU")) { mtu = atoi(v); if (mtu < 576 || mtu > 1420) mtu = 1420; } else if (!strcasecmp(p, "ListenPort")) port = atoi(v);
			else if (!strcasecmp(p, "Address")) { const char *x; for (t = v; t && !addr; t = strchr(t, ','), t = t ? t + 1 + strspn(t + 1, " ") : NULL) if ((addr = dotted(t, &x)) && *x == '/') bits = atoi(x + 1); } else if (!strcasecmp(p, "DNS")) { for (t = v; t && !dns; t = strchr(t, ','), t = t ? t + 1 + strspn(t + 1, " ") : NULL) dns = dotted(t, NULL); }
			else if (!strncasecmp(p, "Post", 4) || !strncasecmp(p, "Pre", 3)) fprintf(stderr, "wireguard: %s is not carried out here\n", line); continue; }
		if (!strcasecmp(p, "PublicKey")) { if (b64key(q->key, v)) return wrong(line, "this is no key"); } else if (!strcasecmp(p, "PresharedKey")) { if (b64key(q->psk, v)) return wrong(line, "this is no key"); } else if (!strcasecmp(p, "PersistentKeepalive")) q->keep = atoi(v);
		else if (!strcasecmp(p, "Endpoint")) { char *c = strrchr(v, ':'); if (!c || *v == '[' || c - v > 79) return wrong(line, "a name or an IPv4 address, a colon and a port"); *c = 0; for (t = v; *t; t++) if (!((*t | 32) >= 'a' && (*t | 32) <= 'z') && !(*t >= '0' && *t <= '9') && *t != '.' && *t != '-') return wrong(line, "a name or an IPv4 address, a colon and a port"); strcpy(q->host, v); q->port = atoi(c + 1); }
		else if (!strcasecmp(p, "AllowedIPs")) for (t = v; t; t = strchr(t, ','), t = t ? t + 1 + strspn(t + 1, " ") : NULL) { const char *x; u32 a = dotted(t, &x); int w = 32; u8 m[4]; if (!a && strncmp(t, "0.0.0.0", 7)) continue;	/* IPv6 */ if (*x == '/') w = atoi(x + 1); if (w < 0 || w > 32) return wrong(line, "what is this?"); if (q->n == NA) return wrong(line, "six networks at most"); be32(m, w ? ~0u << (32 - w) : 0); q->mask[q->n] = get32(m); q->net[q->n++] = a & get32(m); if (w < 2) full = 1; }
	}
	if (!key || !addr || !npeer) return wrong(file, "it needs a PrivateKey, an IPv4 Address and a [Peer]"); crypto_x25519_public_key(me_p, me_s); crypto_wipe(b, 4096); return 0;
}
static u32 look_(const char *name) { char q[90], r[24]; int i; u32 a = dotted(name, NULL); if (a) return a; snprintf(q, sizeof q, "look %s", name); if (pico(q, NULL, 0) < 0) return 0; for (i = 0; i < 100; i++) { usleep(100000); if (pico("looked", r, 20) < 0 || r[0] == '-') return 0; if (r[0] != 'b') return dotted(r, NULL); } return 0; }
static const char *ips(u32 a) { static char b[16]; sprintf(b, "%d.%d.%d.%d", a & 255, a >> 8 & 255, a >> 16 & 255, a >> 24); return b; }
static int width(u32 m) { int n = 0; while (m) n += m & 1, m >>= 1; return n; }
static int tun_open(void)
{
	char q[300], r[16], tty[] = "/dev/hvc0"; unsigned t[16]; int fd, i, k, n = snprintf(q, sizeof q, "tun %s %d %d %d", ips(addr), bits, mtu, port), m = 0; for (i = 0; i < npeer; i++) for (k = 0; k < peer[i].n && m < 6; k++, m++) n += snprintf(q + n, sizeof q - n, " %s/%d", ips(peer[i].net[k]), width(peer[i].mask[k])); if (dns) n += snprintf(q + n, sizeof q - n, " dns %s", ips(dns));
	if (pico(q, r, 16) < 0 || r[0] < '1' || r[0] > '9') return -1; tty[8] = r[0]; if ((fd = open(tty, O_RDWR | 0400, 0)) < 0) return -1; ioctl(fd, 0x5401, t); t[0] = t[1] = t[3] = 0; ((unsigned char *)t)[17 + 5] = 0; ((unsigned char *)t)[17 + 6] = 1; ioctl(fd, 0x5402, t); write(fd, "\1\0\2\0", 5); return fd;
}
static void status(const char *why) { char b[900]; int i, n = snprintf(b, 200, "%s\n%s\n", why, ips(addr)), fd; for (i = 0; i < npeer; i++) { struct peer *p = &peer[i]; u32 h = p->w && p->w->k[0].ok ? now() - p->w->k[0].born : 0; n += snprintf(b + n, 200, "%-28s %s, %u KB in, %u KB out\n", p->host[0] ? p->host : p->ip ? ips(p->ip) : "(has not called yet)", p->last && now() - p->last < 180 && h < 200 ? "connected" : "no answer", p->in / 1024, p->out / 1024); } fd = open(STATUS ".new", O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd < 0) return; write(fd, b, n); close(fd); rename(STATUS ".new", STATUS); }
static int serve(void)
{
	ROOM(u8, b, 2048); ROOM(u8, f, 1600); u32 fn = 0, tick = 0, shown = 0; int i, n; if (conf(DIR_ "/conf")) return 0; status("waiting for the network and the time"); while (time(NULL) < 1700000000) sleep(2);
	for (i = 0; i < npeer; i++) while (peer[i].host[0] && !(peer[i].ip = look_(peer[i].host))) status("its name cannot be found"), sleep(5); if ((tun = tun_open()) < 0) { status("no network interface; is another tunnel running?"); sleep(10); return 1; } status("running");
	for (i = 0; i < npeer; i++) if (peer[i].host[0]) { struct wg *w = room_for(&peer[i]); if (w) wg_ask(&peer[i], w, peer[i].key); }
	for (;;) {
		struct pollfd p = { tun, POLLIN, 0 }; if (poll(&p, 1, 1000) > 0) { if ((n = read(tun, b, 2048)) <= 0) return 1;	/* init starts it again */
			for (i = 0; i < n; ) { u32 want = fn < 4 ? 4 : 4 + (f[0] | f[1] << 8), k; if (want > 1560) return 1; k = want - fn; if (k > (u32)(n - i)) k = n - i; memcpy(f + fn, b + i, k); fn += k; i += k; if (fn >= 4 && fn == 4u + (f[0] | f[1] << 8)) { u32 l = fn - 4; fn = 0; if (f[2]) { if (l > 6) packet(f + 10, l - 6, get32(f + 4), f[8] | f[9] << 8); } else if (l >= 20 && f[4] >> 4 == 4) { struct peer *q = way(get32(f + 20)); if (q) wg_send(q, q->key, f + 4, l); } } } }
		if (now() == tick) continue; tick = now(); for (i = 0; i < npeer; i++) { struct peer *q = &peer[i]; struct wg *w = q->w; if (!w) continue; wg_timer(q, w, q->key); if (q->keep && q->ip && now() - w->tx >= q->keep && fresh(&w->k[0], 170)) wg_data(q, w, &w->k[0], NULL, 0); else if (q->keep && q->ip && !fresh(&w->k[0], 170) && !w->asked) w->tries = 0, wg_ask(q, w, q->key); }
		if (now() - shown > 4) shown = now(), status("running");
	}
}
static int cat_(void) { char b[900]; int fd = open(STATUS, O_RDONLY, 0), n; if (fd < 0) return 1; n = read(fd, b, 899); close(fd); if (n <= 0) return 1; b[n] = 0; fputs(b, stdout); return 0; }
int main(int c, char **v)
{
	const char *k = c > 1 ? v[1] : "status"; int i, fd; if (!strcmp(k, "run")) return serve();
	if (!strcmp(k, "status")) { if (cat_()) { fprintf(stderr, "wireguard: not running; wireguard up FILE.conf\n"); return 1; } return 0; }
	if (!strcmp(k, "key")) { u8 s[32], p[32]; char o[50]; noise(s, 32); s[0] &= 248; s[31] = (s[31] & 127) | 64; crypto_x25519_public_key(p, s); tob64(o, s); printf("PrivateKey = %s\n", o); tob64(o, p); printf("PublicKey  = %s\n", o); return 0; }
	if (syscall(201, 0, 0, 0, 0, 0, 0)) { fprintf(stderr, "wireguard: only root may do this\n"); return 1; }
	if (!strcmp(k, "up")) {
		ROOM(char, b, 4096); int n; mkdir(DIR_, 0700); if (c > 2) { if (conf(v[2])) return 1; fd = open(v[2], O_RDONLY, 0); n = read(fd, b, 4096); close(fd); if ((fd = open(DIR_ "/conf.new", O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0 || write(fd, b, n) != n) { perror(DIR_); return 1; } close(fd); rename(DIR_ "/conf.new", DIR_ "/conf"); crypto_wipe(b, 4096); } else if (conf(DIR_ "/conf")) return 1;
		mkdir("/etc/init.d", 0755); if ((fd = open("/etc/init.d/wireguard", O_WRONLY | O_CREAT | O_TRUNC, 0755)) < 0) { perror("/etc/init.d/wireguard"); return 1; } { static const char s[] = "#!/bin/sh\n# made by `wireguard up`; `wireguard down` ends it\nexec wireguard run\n"; write(fd, s, sizeof s - 1); } close(fd); if (system("chmod 755 /etc/init.d/wireguard; service wireguard stop > /dev/null 2>&1; rm -f " STATUS "; service wireguard start")) { fprintf(stderr, "wireguard: the service did not start\n"); return 1; }
		for (i = 0; i < 30; i++) { sleep(1); fd = open(STATUS, O_RDONLY, 0); n = fd < 0 ? 0 : read(fd, b, 4096 - 1); if (fd >= 0) close(fd); b[n > 0 ? n : 0] = 0; if (strstr(b, " connected,")) break; } cat_(); if (full) printf("Everything from the board goes through it now, apart from its own network.\n"); return i == 30; }
	if (!strcmp(k, "down")) { system("service wireguard stop > /dev/null 2>&1; rm -f /etc/init.d/wireguard"); unlink(STATUS); return 0; }
	fprintf(stderr, "usage: wireguard up [FILE.conf] | down | status | key\n"); return 1;
}
