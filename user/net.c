/* wifi, passwd, date, df */
#include "pico.h"
struct termios { u32 i, o, c, l; u8 line, cc[19]; };
static int ask(const char *q, char *b, u32 max, int hide)
{
	struct termios t; int tty = sys(NR_ioctl, 0, 0x5401, &t) >= 0; long r;
	ps(q); flush();
	if (tty && hide) { t.l &= ~8; sys(NR_ioctl, 0, 0x5402, &t); }
	r = sys(NR_read, 0, b, max - 1);
	if (tty && hide) { t.l |= 8; sys(NR_ioctl, 0, 0x5402, &t); ps("\n"); }
	if (r < 0) r = 0;
	while (r && (b[r - 1] == '\n' || b[r - 1] == '\r')) r--;
	b[r] = 0; return r;
}
static void nap(u32 ms) { struct ts t = { ms / 1000, ms % 1000 * 1000000 }; sys(NR_nanosleep, 1, 0, &t, 0); }
int wifi_main(int c, char **v)
{
	char *const b = scratch, *const q = scratch + 800; long r; int i; char *p;
	if (c < 2 || !strcmp(v[1], "status")) { if ((r = pico("net", b, 768)) < 0) return fail("wifi", r); ps(b); return 0; }
	if (!strcmp(v[1], "scan")) {
		if ((r = pico("scan", NULL, 0)) < 0) return fail("wifi", r);
		for (i = 0; i < 40; i++) { nap(250); if ((r = pico("scanned", b, 768)) < 0) return fail("wifi", r); if (b[0] == 'd') break; }
		ps("  dBm  lock  name\n");
		for (p = strchr(b, '\n'); p && p[1]; ) {
			char *a = p + 1, *l = strchr(a, ' '), *n = l ? strchr(l + 1, ' ') : NULL;
			p = strchr(a, '\n'); if (p) *p = 0;
			if (!n) break;
			*l = 0; pf("%5s  %s   %s\n", a, l[1] == '1' ? "yes" : "no ", n + 1);
		}
		return 0;
	}
	if (!strcmp(v[1], "join") && c > 2) {
		u32 n = strlen(v[2]);
		if (n > 32) return fail(v[2], 22);
		memcpy(q, "join\n", 5); memcpy(q + 5, v[2], n); q[5 + n] = '\n'; p = q + 6 + n; *p = 0;
		if (c > 3) { if (strlen(v[3]) > 63) return fail("password", 22); memcpy(p, v[3], strlen(v[3]) + 1); }
		else ask("Wi-Fi password (empty if none): ", p, 64, 1);
		if (*p && strlen(p) < 8) { ps("Wi-Fi passwords have at least 8 characters\n"); return 1; }
		if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r);
		if (store("/data/etc/wifi", q + 5, strlen(q + 5))) return 1;
	}
	else if (!strcmp(v[1], "country") && c == 3 && strlen(v[2]) == 2) {	/* which channels are allowed */
		memcpy(q, "country ", 8); memcpy(q + 8, v[2], 3); if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r);
		if (store("/data/etc/country", v[2], 2)) return 1;
		ps("saved; it counts from the next start of the radio (reboot if it is on)\n"); return 0;
	}
	else if (!strcmp(v[1], "on")) { memcpy(q, "join\n", 6); if ((r = load("/data/etc/wifi", q + 5, 100)) <= 0) return fail("no saved network, use wifi join NAME", 2); if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r); }
	else if (!strcmp(v[1], "off")) return (r = pico("leave", NULL, 0)) < 0 ? fail("wifi", r) : 0;
	else if (!strcmp(v[1], "forget")) { sys(NR_unlink, "/data/etc/wifi"); return (r = pico("leave", NULL, 0)) < 0 ? fail("wifi", r) : 0; }
	else { ps("usage: wifi [scan | join NAME [PASSWORD] | on | off | forget | country XX]\n"); return 1; }
	for (i = 0; i < 100; i++) { nap(250); if (pico("net", b, 768) < 0 || strstr(b, ", connected") || strstr(b, ", wrong") || (i > 60 && strstr(b, "not found"))) break; }
	ps(b); return strstr(b, ", connected") ? 0 : 1;
}
int passwd_main(int c, char **v)
{
	char *const q = scratch, *const a = scratch + 200, *const r = scratch + 400; long e;
	if (c > 1) {
		if (strcmp(v[1], "off")) { ps("usage: passwd [off]\n"); return 1; }
		if (pico("nopw", NULL, 0) < 0) { ps("add a key first, with sshkey\n"); return 1; }
		sys(NR_unlink, "/data/etc/ssh_password"); ps("Only keys can log in now.\n"); return 0;
	}
	memcpy(q, "passwd ", 8);
	if (ask("New SSH password (6 or more characters): ", q + 7, 100, 1) < 6) { ps("too short, nothing changed\n"); return 1; }
	ask("Again: ", a, 100, 1);
	if (strcmp(q + 7, a)) { ps("they differ, nothing changed\n"); return 1; }
	e = pico(q, r, 97); memset(q, 0, 400);
	if (e < 0) return fail("passwd", e);
	if (strlen(r) != 96 || store("/data/etc/ssh_password", r, 96)) return 1;
	ps("Saved. SSH: ssh pico@pico.local\n"); return 0;
}
/* Keys that may log in: up to four, one line of KEYREC characters each. */
static int b64(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; }
int sshkey_main(int c, char **v)
{
	char *const f = scratch, *const in = scratch + 400, *p, *e, q[80]; long n = load("/data/etc/ssh_keys", f, 4 * KEYREC + 1), r, i, k = 0, bits = 0; u32 a = 0; u8 *const o = (u8 *)scratch + 1000;
	if (n < 0) n = 0;
	n /= KEYREC;
	if (c == 1) { for (i = 0; i < n; i++) { f[(i + 1) * KEYREC - 1] = 0; pf("%d  %s\n", (int)i + 1, f + i * KEYREC + 65); } if (!n) ps("no keys; from the other computer: ssh pico@pico.local sshkey add < ~/.ssh/id_ed25519.pub\n"); return 0; }
	if (!strcmp(v[1], "del") && c == 3 && (i = num(v[2], NULL)) > 0 && i <= n) memmove(f + (i - 1) * KEYREC, f + i * KEYREC, (n - i) * KEYREC), n--;
	else if (!strcmp(v[1], "add")) {
		if (n == 4) { ps("four keys already; sshkey del 1 makes room\n"); return 1; }
		for (i = 2; i < c && k + strlen(v[i]) < 500; i++) { memcpy(in + k, v[i], strlen(v[i])); k += strlen(v[i]); in[k++] = ' '; }
		if (c == 2) while (k < 500 && (r = sys(NR_read, 0, in + k, 500 - k)) > 0) { k += r; if (in[k - 1] == '\n') break; }
		in[k] = 0; for (e = in; (u8)*e >= 32; e++) ; *e = 0;
		for (p = strstr(in, "ssh-ed25519 "), i = 0, p = p ? p + 12 : e; i < 51 && (r = b64(*p)) >= 0; p++) { a = a << 6 | r; if ((bits += 6) >= 8) bits -= 8, o[i++] = a >> bits; }
		if (i < 51 || memcmp(o, "\0\0\0\x0bssh-ed25519\0\0\0\x20", 19)) { ps("this is not an ssh-ed25519 public key; ssh-keygen -t ed25519 makes one\n"); return 1; }
		while (*p && *p != ' ') p++;
		while (*p == ' ') p++;
		p[30] = 0; e = f + n++ * KEYREC; memset(e, ' ', KEYREC);
		for (i = 0; i < 32; i++) e[2 * i] = "0123456789abcdef"[o[19 + i] >> 4], e[2 * i + 1] = "0123456789abcdef"[o[19 + i] & 15];
		memcpy(e + 65, *p ? p : "key", *p ? strlen(p) : 3); e[KEYREC - 1] = '\n';
	}
	else { ps("usage: sshkey [add [KEY] | del NUMBER]\n"); return 1; }
	if (store("/data/etc/ssh_keys", f, n * KEYREC)) return 1;
	for (i = 0; i < 4; i++) { memcpy(q, "sshkey 0", 9); q[7] += i; if (i < n) q[8] = ' ', memcpy(q + 9, f + i * KEYREC, 64), q[73] = 0; if ((r = pico(q, NULL, 0)) < 0) return fail("sshkey", r); }
	pf("%d of 4 keys may log in\n", (int)n);
	if (!n && load("/data/etc/ssh_password", in, 2) < 0) ps("There is no password either: set one now with passwd, or only USB will work.\n");
	return 0;
}
/* A TCP connection as a file descriptor, or a negative error. */
static int dial(const char *host, const char *port, char *line)
{
	char q[96], r[16]; struct termios t; int i, fd; long e; u32 n = strlen(host), m = strlen(port); char tty[] = "/dev/hvc0";
	if (n + m > 70) return -36;
	memcpy(q, "dial ", 5); memcpy(q + 5, host, n); q[5 + n] = ' '; memcpy(q + 6 + n, port, m + 1);
	if ((e = pico(q, r, sizeof r)) < 0) return e;
	memcpy(line, "line ", 5); line[5] = r[0]; line[6] = 0; tty[8] = r[0];
	if ((fd = sys(NR_open, tty, 2 | 0400, 0)) < 0) return fd;
	sys(NR_ioctl, fd, 0x5401, &t); t.i = t.o = t.l = 0; t.cc[6] = 0; t.cc[5] = 2; sys(NR_ioctl, fd, 0x5402, &t);
	for (i = 0; i < 100; i++) {
		if ((e = pico(line, r, sizeof r)) < 0) break;
		if (r[0] == 'o' || !strcmp(r, "closed")) return fd;
		if (r[0] == 'f') { e = -111; break; }
		nap(100); e = -110;
	}
	sys(NR_close, fd); return e;
}
/* Waits up to 0.2 s: bytes read, 0 for nothing yet, -1 when the other side has finished. */
static long hear(int fd, char *b, u32 n, const char *line)
{
	char r[16]; long k = sys(NR_read, fd, b, n);
	if (k > 0) return k;
	if (pico(line, r, sizeof r) >= 0 && r[0] == 'o') return 0;
	k = sys(NR_read, fd, b, n); return k > 0 ? k : -1;
}
static int say(int fd, const char *b, u32 n)
{ long r; while (n) { if ((r = sys(NR_write, fd, b, n)) <= 0) return -1; b += r; n -= r; } return 0; }
int nc_main(int c, char **v)
{
	char line[8]; struct { int fd; short ev, re; } p[2] = { { 0, 1, 0 }, { 0, 1, 0 } }; long r; int fd, n = 2, quiet = 0;
	if (c != 3) { ps("usage: nc HOST PORT   (keyboard or pipe in, answers out)\n"); return 1; }
	if ((fd = dial(v[1], v[2], line)) < 0) return fail(v[1], fd);
	for (p[0].fd = fd; quiet < 15; ) {	/* after the input ends, stay until it is silent for 3 s */
		if (sys(NR_poll, p, n, 200) < 0) break;
		if (n > 1 && p[1].re) { if ((r = sys(NR_read, 0, scratch, 1024)) <= 0) n = 1; else if (say(fd, scratch, r)) break; }
		if (p[0].re || !(n > 1 && p[1].re)) { if ((r = hear(fd, scratch, 1024, line)) < 0) break; if (r > 0) { quiet = 0; sys(NR_write, 1, scratch, r); } else if (n == 1) quiet++; }
	}
	sys(NR_close, fd); return 0;
}
int get_main(int c, char **v)
{
	char *const url = scratch + 1024, *const b = scratch, line[8], *h, *p, *q, *path; const char *port = "80"; int fd, out = 1, hops = 0, code, idle; long r, n; u32 got = 0, want = 0;
	if (c < 2 || c > 3 || strlen(v[1]) > 500) { ps("usage: get http://HOST/PATH [FILE]\n"); return 1; }
	memcpy(url, v[1], strlen(v[1]) + 1);
again:
	h = url; port = "80";
	if (!strncmp(h, "https://", 8)) { ps("get: https is not supported, only http\n"); return 1; }
	if (!strncmp(h, "http://", 7)) h += 7;
	path = strchr(h, '/');
	/* request: built in b, with the path sent straight from the URL */
	memcpy(b, "GET /", 5); n = 5; if (path) { *path++ = 0; r = strlen(path); memcpy(b + n, path, r); n += r; }
	r = strlen(h); memcpy(b + n, " HTTP/1.0\r\nHost: ", 17); n += 17; memcpy(b + n, h, r); n += r;
	memcpy(b + n, "\r\nUser-Agent: PicoLinux\r\nConnection: close\r\n\r\n", 48); n += 48;
	if ((p = strchr(h, ':'))) *p = 0, port = p + 1;
	if ((fd = dial(h, port, line)) < 0) return fail(h, fd);
	if (say(fd, b, n)) return fail(h, 32);
	for (n = 0, idle = 0, q = NULL; n < 1000 && !q && idle < 75; ) { r = hear(fd, b + n, 1000 - n, line); if (r < 0) break; idle = r ? 0 : idle + 1; n += r; b[n] = 0; q = strstr(b, "\r\n\r\n"); }
	if (!q || n < 12) { sys(NR_close, fd); return fail(h, 71); }
	*q = 0; q += 4; code = num(b + 9, NULL);
	for (p = b; (p = strchr(p, '\n')); ) { p++; if (!strncmp(p, "Content-Length: ", 16) || !strncmp(p, "content-length: ", 16)) want = num(p + 16, NULL);
		if (code / 100 == 3 && hops < 4 && (!strncmp(p, "Location: ", 10) || !strncmp(p, "location: ", 10))) {
			char *e = p + 10; for (r = 0; e[r] && e[r] != '\r' && r < 500; r++) ; if (e[0] == '/') { ps("get: moved to "); e[r] = 0; ps(e); pc('\n'); sys(NR_close, fd); return 1; }
			memcpy(url, e, r); url[r] = 0; sys(NR_close, fd); hops++; goto again; } }
	if (code != 200) { if ((p = strchr(b, '\r'))) *p = 0; pf("get: %s\n", b); sys(NR_close, fd); return 1; }
	if (c > 2 && (out = sys(NR_open, v[2], 01101, 0644)) < 0) { sys(NR_close, fd); return fail(v[2], out); }
	for (p = q, r = b + n - q, idle = 0; r >= 0 && idle < 75 && !(want && got >= want); p = b, r = hear(fd, b, 1024, line)) { idle = r ? 0 : idle + 1; got += r; if (r && (n = sys(NR_write, out, p, r)) < 0) { fail(v[2], n); got = 0; break; } }
	sys(NR_close, fd);
	if (c > 2) pf("%u bytes\n", got);
	return !got || (want && got != want);
}
static const u8 mdays[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
int date_main(int c, char **v)
{
	static const char wd[] = "ThuFriSatSunMonTueWed", mn[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	struct ts t; u32 s, d, y = 1970, m = 0, l, i; const char *tz = NULL; int off = 2, dst = 1, pass; (void)c; (void)v;
	for (i = 0; environ[i]; i++) if (!strncmp(environ[i], "TZ=", 3)) tz = environ[i] + 3;
	if (tz) { dst = 0; off = *tz == '-' ? -(int)num(tz + 1, NULL) : (int)num(tz, NULL); }
	sys(NR_clock_gettime, 0, &t);
	if (t.s < 1700000000) ps("(clock not set yet, it needs the network)\n");
	for (pass = 0; pass < 2; pass++) {	/* second pass if EU summer time applies */
		s = (u32)t.s + off * 3600 + (pass ? 3600 : 0); d = s / 86400; s %= 86400; y = 1970; m = 0;
		for (i = d; ; y++) { l = y % 4 == 0 && (y % 100 || y % 400 == 0); if (i < 365 + l) break; i -= 365 + l; }
		for (; ; m++) { u32 k = mdays[m] + (m == 1 && l); if (i < k) break; i -= k; }
		if (!dst || pass) break;
		{	/* last Sunday of March 01:00 UTC to last Sunday of October 01:00 UTC */
			u32 last = 31 - (d + (31 - (i + 1)) + 4) % 7, utc = (i + 1) * 24 + s / 3600 - off;
			if (!((m > 2 && m < 9) || (m == 2 && utc >= last * 24 + 1) || (m == 9 && utc < last * 24 + 1))) break;
		}
	}
	pf("%c%c%c %u %c%c%c %u  %02u:%02u:%02u\n", wd[d % 7 * 3], wd[d % 7 * 3 + 1], wd[d % 7 * 3 + 2], i + 1, mn[m * 3], mn[m * 3 + 1], mn[m * 3 + 2], y, s / 3600, s / 60 % 60, s % 60);
	return 0;
}
int df_main(int c, char **v)
{
	struct { u32 type, bs; u64 blocks, bfree, bavail, files, ffree; u32 f[2], nl, fr, fl, sp[4]; } s; long r; (void)c; (void)v;
	if ((r = sys(266, "/data", 88, &s)) < 0) return fail("/data", r);
	pf("/data  %u KB total  %u KB free\n", (u32)s.blocks * (s.bs / 1024), (u32)s.bavail * (s.bs / 1024)); return 0;
}
