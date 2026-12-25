/* wifi, passwd, date, df */
#include "pico.h"
struct termios { u32 i, o, c, l; u8 line, cc[19]; };
long pico(const char *q, char *r, u32 max)
{
	int fd = sys(NR_open, "/dev/pico", 2, 0); long n;
	if (fd < 0) return fd;
	n = sys(NR_write, fd, q, strlen(q));
	if (n >= 0 && r) { n = sys(NR_read, fd, r, max - 1); r[n > 0 ? n : 0] = 0; }
	sys(NR_close, fd); return n;
}
long load(const char *p, char *b, u32 n)
{ int fd = sys(NR_open, p, 0, 0); long r; if (fd < 0) return fd; r = sys(NR_read, fd, b, n - 1); b[r > 0 ? r : 0] = 0; sys(NR_close, fd); return r; }
int store(const char *p, const char *b, u32 n)
{ int fd = sys(NR_open, p, 01101, 0600); long r; if (fd < 0) return fail(p, fd); r = sys(NR_write, fd, b, n); sys(NR_close, fd); return r < 0 ? fail(p, r) : 0; }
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
		if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r);
		if (store("/data/etc/wifi", q + 5, strlen(q + 5))) return 1;
	}
	else if (!strcmp(v[1], "on")) { memcpy(q, "join\n", 6); if ((r = load("/data/etc/wifi", q + 5, 100)) <= 0) return fail("no saved network, use wifi join NAME", 2); if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r); }
	else if (!strcmp(v[1], "off")) return (r = pico("leave", NULL, 0)) < 0 ? fail("wifi", r) : 0;
	else if (!strcmp(v[1], "forget")) { sys(NR_unlink, "/data/etc/wifi"); return (r = pico("leave", NULL, 0)) < 0 ? fail("wifi", r) : 0; }
	else { ps("usage: wifi [scan | join NAME [PASSWORD] | on | off | forget]\n"); return 1; }
	for (i = 0; i < 100; i++) { nap(250); if (pico("net", b, 768) < 0 || strstr(b, ", connected") || strstr(b, ", wrong") || (i > 60 && strstr(b, "not found"))) break; }
	ps(b); return strstr(b, ", connected") ? 0 : 1;
}
int passwd_main(int c, char **v)
{
	char *const q = scratch, *const a = scratch + 200, *const r = scratch + 400; long e; (void)c; (void)v;
	memcpy(q, "passwd ", 8);
	if (ask("New SSH password (6 or more characters): ", q + 7, 100, 1) < 6) { ps("too short, nothing changed\n"); return 1; }
	ask("Again: ", a, 100, 1);
	if (strcmp(q + 7, a)) { ps("they differ, nothing changed\n"); return 1; }
	e = pico(q, r, 97); memset(q, 0, 400);
	if (e < 0) return fail("passwd", e);
	if (strlen(r) != 96 || store("/data/etc/ssh_password", r, 96)) return 1;
	ps("Saved. SSH: ssh pico@pico.local\n"); return 0;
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
