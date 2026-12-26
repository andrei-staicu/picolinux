#include "pico.h"
/* Buffers overlap the shell's: a process is one or the other. */
#define buf scratch
#define BUF 1024

static int cat_fd(int fd)
{ long r; while ((r = sys(NR_read, fd, buf, BUF)) > 0) { long i = 0, w;
	while (i < r) { if ((w = sys(NR_write, 1, buf + i, r - i)) < 0) return w; i += w; } } return r; }
int cat_main(int c, char **v)
{
	int i, fd, ret = 0; long r;
	if (c < 2) return (r = cat_fd(0)) < 0 ? fail("cat", r) : 0;
	for (i = 1; i < c; i++) {
		if ((fd = sys(NR_open, v[i], 0, 0)) < 0) { ret = fail(v[i], fd); continue; }
		if ((r = cat_fd(fd)) < 0) ret = fail(v[i], r);
		sys(NR_close, fd);
	}
	return ret;
}
int echo_main(int c, char **v)
{
	int i = 1, nl = 1;
	if (c > 1 && !strcmp(v[1], "-n")) nl = 0, i++;
	for (; i < c; i++) { ps(v[i]); if (i + 1 < c) pc(' '); }
	if (nl) pc('\n');
	return 0;
}
static void ls_one(const char *dir, const char *name, int lng)
{
	char *const path = scratch + 1024, *const tgt = scratch + 1280; struct stat64 st; long r = 0; u32 n = strlen(dir), i;
	if (!lng) { ps(name); return; }
	if (n + strlen(name) + 2 > 256) return;
	memcpy(path, dir, n); if (n && dir[n - 1] != '/') path[n++] = '/';
	memcpy(path + n, name, strlen(name) + 1);
	if ((r = sys(NR_lstat64, path, &st)) < 0) { ps(name); return; }
	pc(ISDIR(st.mode) ? 'd' : ISLNK(st.mode) ? 'l' : ISCHR(st.mode) ? 'c' : '-');
	for (i = 0; i < 9; i++) pc(st.mode & (256 >> i) ? "rwx"[i % 3] : '-');
	pf(" %7u %s", (u32)st.size, name);
	if (ISLNK(st.mode) && (r = sys(85, path, tgt, 128 - 1)) > 0) { tgt[r] = 0; pf(" -> %s", tgt); }
}
int ls_main(int c, char **v)
{
	int i = 1, lng = 0, ret = 0, many, wide = sys(NR_ioctl, 1, 0x5401, scratch) >= 0; struct stat64 st;
	for (; i < c && v[i][0] == '-' && v[i][1]; i++) if (strchr(v[i], 'l')) lng = 1;
	many = c - i > 1;
	do {
		const char *d = i < c ? v[i] : "."; char name[NAMELEN] = ""; long r;
		if ((r = sys(NR_stat64, d, &st)) < 0) { ret = fail(d, r); continue; }
		if (!ISDIR(st.mode)) { ls_one("", d, lng); pc('\n'); continue; }
		if (many) pf("%s:\n", d);
		int col = 0;
		while (nextname(d, NULL, name, name) > 0) {
			if (lng || !wide) { ls_one(d, name, lng); pc('\n'); }
			else { pf("%-12s", name); if (++col % 6 == 0) pc('\n'); }
		}
		if (col % 6) pc('\n');
	} while (++i < c);
	return ret;
}
static int each(int c, char **v, int nr, int a)
{ int i, r, ret = 0; for (i = 1; i < c; i++) if ((r = sys(nr, v[i], a)) < 0) ret = fail(v[i], r); return ret; }
int mkdir_main(int c, char **v) { return each(c, v, NR_mkdir, 0755); }
int rmdir_main(int c, char **v) { return each(c, v, NR_rmdir, 0); }
int rm_main(int c, char **v) { return each(c, v, NR_unlink, 0); }
int umount_main(int c, char **v) { return each(c, v, NR_umount2, 0); }
int touch_main(int c, char **v)
{ int i, fd, ret = 0; for (i = 1; i < c; i++) if ((fd = sys(NR_open, v[i], 0101, 0644)) < 0) ret = fail(v[i], fd); return ret; }
int mv_main(int c, char **v)
{ int r; if (c != 3) return fail("mv", 22); r = sys(NR_rename, v[1], v[2]); return r < 0 ? fail(v[2], r) : 0; }
int cp_main(int c, char **v)
{
	int a, b; long r, w;
	if (c != 3) return fail("cp", 22);
	if ((a = sys(NR_open, v[1], 0, 0)) < 0) return fail(v[1], a);
	if ((b = sys(NR_open, v[2], 01101, 0755)) < 0) return fail(v[2], b);
	while ((r = sys(NR_read, a, buf, BUF)) > 0)
		if ((w = sys(NR_write, b, buf, r)) != r) return fail(v[2], w < 0 ? w : 28);
	return r < 0 ? fail(v[1], r) : 0;
}
int mount_main(int c, char **v)
{
	int r; char *a[2]; 
	if (c == 1) { a[0] = "cat"; a[1] = "/proc/mounts"; return cat_main(2, a); }
	if (c != 5 || strcmp(v[1], "-t")) return fail("mount -t TYPE DEV DIR", 22);
	r = sys(NR_mount, v[3], v[4], v[2], 0, 0); return r < 0 ? fail(v[4], r) : 0;
}
int uname_main(int c, char **v)
{
	char (*u)[65] = (void *)scratch; sys(NR_uname, u);
	if (c > 1) pf("%s %s %s %s %s\n", u[0], u[1], u[2], u[3], u[4]); else pf("%s\n", u[0]);
	return 0;
}
static long slurp(const char *p, char *b, u32 n)
{
	int fd = sys(NR_open, p, 0, 0); long r, t = 0;
	if (fd < 0) return fd;
	while (t < (long)n - 1 && (r = sys(NR_read, fd, b + t, n - 1 - t)) > 0) t += r;
	b[t] = 0; sys(NR_close, fd); return t;
}
static u32 field(const char *k) { char *p = strstr(buf, k); if (!p) return 0; p += strlen(k); while (*p == ' ' || *p == ':' || *p == '\t') p++; return num(p, NULL); }
int free_main(int c, char **v)
{
	u32 t, f, a; (void)c; (void)v;
	slurp("/proc/meminfo", buf, BUF);
	t = field("MemTotal"); f = field("MemFree"); a = field("MemAvailable");
	pf("        total     used     free    avail\nMem: %5u KB %5u KB %5u KB %5u KB\n", t, t - f, f, a);
	return 0;
}
int ps_main(int c, char **v)
{
	char *const d = scratch + 1408; char p[24]; int fd = sys(NR_open, "/proc", 0, 0); long r, o; (void)c; (void)v;
	pf("  PID  PPID S    VM KB NAME\n");
	while ((r = sys(NR_getdents64, fd, d, 512)) > 0)
		for (o = 0; o < r; ) {
			struct dirent64 *e = (void *)(d + o); char *q, *n, *z; u32 l = strlen(e->name); o += e->reclen;
			if (e->name[0] < '0' || e->name[0] > '9') continue;
			memcpy(p, "/proc/", 6); memcpy(p + 6, e->name, l); memcpy(p + 6 + l, "/stat", 6);
			if (slurp(p, buf, BUF) <= 0) continue;
			n = strchr(buf, '('); if (!n) continue;
			for (z = q = n; *q; q++) if (*q == ')') z = q;
			if (z == n) continue;
			*z = 0;
			char st = z[2]; const char *pp; u32 ppid = num(z + 4, &pp), mem = 0;
			for (int i = 0; i < 18 && *pp; i++) { while (*pp == ' ') pp++; while (*pp && *pp != ' ') pp++; }
			mem = num(pp + (*pp == ' '), NULL);
			char name[20]; u32 nl = strlen(n + 1); if (nl > 19) nl = 19; memcpy(name, n + 1, nl); name[nl] = 0;
			pf("%5s %5u %c %8u %s\n", e->name, ppid, st, mem >> 10, name);
		}
	return 0;
}
int kill_main(int c, char **v)
{
	int s = 15, i = 1, r, ret = 0;
	if (c > 1 && v[1][0] == '-') s = num(v[1] + 1, NULL), i++;
	for (; i < c; i++) if ((r = sys(NR_kill, num(v[i], NULL), s)) < 0) ret = fail(v[i], r);
	return ret;
}
int sleep_main(int c, char **v)
{
	struct ts t = {0, 0}; const char *e; u32 m = 100000000;
	if (c < 2) return fail("sleep", 22);
	t.s = num(v[1], &e);
	if (*e == '.') while (*++e >= '0' && *e <= '9' && m) t.ns += (*e - '0') * m, m /= 10;
	sys(NR_nanosleep, 1, 0, &t, 0); return 0;
}
int uptime_main(int c, char **v)
{ struct ts t; (void)c; (void)v; sys(NR_clock_gettime, 1, &t); u32 q = t.s; pf("up %u:%02u:%02u.%02u\n", q / 3600, q / 60 % 60, q % 60, (u32)t.ns / 10000000); return 0; }
int dmesg_main(int c, char **v)
{
	long r = sys(NR_syslog, 10, 0, 0), i; char *b; int nl = 1; (void)c; (void)v;
	if (r <= 0) return fail("dmesg", r);
	b = (char *)sys(NR_mmap2, 0, r, 3, 0x22, -1, 0);
	if ((u32)b > 0xfffff000u) return fail("dmesg", (long)b);
	r = sys(NR_syslog, 3, b, r);
	for (i = 0; i < r; i++) { if (nl && b[i] == '<') while (i < r && b[i] != '>') i++; else pc(b[i]); nl = b[i] == '\n'; }
	return 0;
}
int hexdump_main(int c, char **v)
{
	int fd = 0, i; long r; u32 o = 0;
	if (c > 1 && (fd = sys(NR_open, v[1], 0, 0)) < 0) return fail(v[1], fd);
	while ((r = sys(NR_read, fd, buf, 16)) > 0) {
		pf("%08x ", o); o += r;
		for (i = 0; i < 16; i++) if (i < r) pf(" %02x", (u8)buf[i]); else ps("   ");
		ps("  "); for (i = 0; i < r; i++) pc(buf[i] >= 32 && buf[i] < 127 ? buf[i] : '.');
		pc('\n');
	}
	return 0;
}
/* line reader shared by grep/head/wc */
static int rfd; static u32 rp, rn; 
#define rb (scratch + 1408)	/* never together with d */
static int gc(void) { if (rp == rn) { long r = sys(NR_read, rfd, rb, 384); if (r <= 0) return -1; rn = r; rp = 0; } return (u8)rb[rp++]; }
static int openarg(int c, char **v, int i) { rfd = 0; if (i < c && (rfd = sys(NR_open, v[i], 0, 0)) < 0) { fail(v[i], rfd); return -1; } return 0; }
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c | 32 : c; }
static int found(const char *s, const char *p, int ic)
{
	const char *a, *b;
	for (;; s++) {
		for (a = s, b = p; *b && (ic ? lower(*a) == lower(*b) : *a == *b); a++, b++) ;
		if (!*b) return 1;
		if (!*s) return 0;
	}
}
int grep_main(int c, char **v)
{
	int i = 1, inv = 0, ic = 0, hit = 1, ch; u32 n = 0;
	for (; i < c && v[i][0] == '-'; i++) { if (strchr(v[i], 'v')) inv = 1; if (strchr(v[i], 'i')) ic = 1; }
	if (i >= c) return fail("grep", 22);
	const char *pat = v[i++]; if (openarg(c, v, i)) return 2;
	do { ch = gc();
		if (ch == '\n' || (ch < 0 && n)) { buf[n] = 0; if (found(buf, pat, ic) != inv) { ps(buf); pc('\n'); hit = 0; } n = 0; }
		else if (ch >= 0 && n < BUF - 1) buf[n++] = ch;
	} while (ch >= 0);
	return hit;
}
int head_main(int c, char **v)
{
	int i = 1, ch; u32 n = 10;
	if (c > 2 && !strcmp(v[1], "-n")) n = num(v[2], NULL), i = 3;
	else if (c > 1 && v[1][0] == '-') n = num(v[1] + 1, NULL), i = 2;
	if (openarg(c, v, i)) return 1;
	while (n && (ch = gc()) >= 0) { pc(ch); if (ch == '\n') n--; }
	return 0;
}
int tail_main(int c, char **v)
{
	int n = 10, i = 1, fd = 0; u32 room = 4096, len = 0, k; long r; char *b = (char *)sys(NR_mmap2, 0, room, 3, 0x22, -1, 0);
	if (c > 1 && v[1][0] == '-' && v[1][1]) { n = num(v[1] + 1 + (v[1][1] == 'n'), NULL); i++; if (!strcmp(v[1], "-n") && c > 2) n = num(v[i++], NULL); }
	if (i < c && (fd = sys(NR_open, v[i], 0, 0)) < 0) return fail(v[i], fd);
	while ((u32)b <= 0xfffff000u && (r = sys(NR_read, fd, b + len, room - len)) > 0)
		if ((len += r) == room) {	/* keep more, or only the second half when RAM is short */
			char *m = (char *)sys(NR_mmap2, 0, room * 2, 3, 0x22, -1, 0);
			if ((u32)m > 0xfffff000u) { len /= 2; memcpy(b, b + len, len); }
			else { memcpy(m, b, len); sys(91, b, room); b = m; room *= 2; }
		}
	if ((u32)b > 0xfffff000u) return fail("tail", 12);
	for (k = len; k && n; k--) if (b[k - 1] == '\n' && k != len && !--n) break;
	for (; k < len && (r = sys(NR_write, 1, b + k, len - k)) > 0; k += r) ;
	return 0;
}
/* The far end of `scp -O`: one line per file, and a zero byte as the answer to everything. */
static int ack(void) { u8 c = 1; return sys(NR_read, 0, &c, 1) == 1 && !c ? 0 : -1; }
int scp_main(int c, char **v)
{
	char *const l = scratch, *const path = scratch + 256, *p, *q; int i = 1, k, sink = 0, fd, ret = 0; long r; u32 n, left; struct stat64 st;
	for (; i < c && v[i][0] == '-'; i++) if (strchr(v[i], 't')) sink = 1; else if (strchr(v[i], 'f')) sink = 2;
	if (!sink || i >= c) { ps("run it on the other computer:  scp -O FILE pico@pico.local:/data/\n                               scp -O pico@pico.local:/data/FILE .\n"); return 1; }
	if (sink == 2) {
		if (ack()) return 1;
		for (; i < c; i++) {
			if ((fd = sys(NR_open, v[i], 0, 0)) < 0 || sys(NR_stat64, v[i], &st) < 0 || ISDIR(st.mode)) { pf("\1scp: %s: not a readable file\n", v[i]); flush(); ret = 1; if (fd >= 0) sys(NR_close, fd); continue; }
			for (p = q = v[i]; *q; q++) if (*q == '/') p = q + 1;
			pf("C0644 %u %s\n", (u32)st.size, p); flush(); if (ack()) return 1;
			for (left = st.size; left && (r = sys(NR_read, fd, buf, left > BUF ? BUF : left)) > 0; left -= r) if (sys(NR_write, 1, buf, r) != r) return 1;
			sys(NR_close, fd); sys(NR_write, 1, "", 1); if (left || ack()) return 1;
		}
		return ret;
	}
	sys(NR_write, 1, "", 1);
	for (;;) {
		for (k = 0; k < 250 && sys(NR_read, 0, l + k, 1) == 1 && l[k] != '\n'; k++) ;
		if (!k) return ret;
		l[k] = 0;
		if (l[0] == 'T') { sys(NR_write, 1, "", 1); continue; }
		if (l[0] != 'C' || !(p = strchr(l, ' ')) || !(q = strchr(p + 1, ' '))) { ps("\1scp: only files\n"); return 1; }
		n = num(p + 1, NULL); r = sys(NR_stat64, v[i], &st); k = strlen(v[i]); if (k + strlen(q) > 250) return 1;
		memcpy(path, v[i], k + 1); if (r >= 0 && ISDIR(st.mode)) { path[k] = '/'; memcpy(path + k + 1, q + 1, strlen(q)); }
		if ((fd = sys(NR_open, path, 01101, 0644)) < 0) { pf("\1scp: %s cannot be written; use /data or /tmp\n", path); flush(); ret = 1; continue; }
		sys(NR_write, 1, "", 1);
		for (left = n, r = 0; left; left -= k) { if ((k = sys(NR_read, 0, buf, left > BUF ? BUF : left)) <= 0) return 1; if (r >= 0) r = sys(NR_write, fd, buf, k); }
		sys(NR_close, fd); ack();
		if (r < 0) { pf("\1scp: %s: no space left\n", path); flush(); ret = 1; } else sys(NR_write, 1, "", 1);
	}
}
int wc_main(int c, char **v)
{
	u32 l = 0, w = 0, b = 0; int in = 0, ch;
	if (openarg(c, v, 1)) return 1;
	while ((ch = gc()) >= 0) { b++; if (ch == '\n') l++; if (ch <= ' ') in = 0; else if (!in) in = 1, w++; }
	pf("%7u %7u %7u\n", l, w, b); return 0;
}
int clear_main(int c, char **v) { (void)c; (void)v; ps("\033[H\033[2J"); return 0; }
int reboot_main(int c, char **v)
{
	int boot = c > 1 && !strcmp(v[1], "bootsel");
	ps(boot ? "Entering BOOTSEL (USB drive) mode\n" : "Rebooting\n"); flush();
	sys(NR_sync);
	return fail("reboot", sys(NR_reboot, 0xfee1dead, 672274793, boot ? 0xa1b2c3d4 : 0x01234567, "bootsel"));
}
/* ---- hardware: no MMU, so registers are directly reachable ---- */
#define SIO 0xd0000000u
#define IO_BANK0 0x40028000u
#define PADS_BANK0 0x40038000u
#define ADC 0x400a0000u
#define RESETS 0x40020000u
#define SETB 0x2000u
#define CLRB 0x3000u
int gpio_main(int c, char **v)
{
	static const char *const f[] = { "hstx", "spi", "uart", "i2c", "pwm", "sio", "pio0", "pio1", "pio2", "clk", "usb", "uart2" };
	u32 p, i;
	if (c < 2) {
		u32 in = R32(SIO + 4), oe = R32(SIO + 0x30);
		for (i = 0; i < 29; i++) {
			u32 fn = R32(IO_BANK0 + i * 8 + 4) & 31;
			if (i > 22 && i < 26) continue;	/* wired to the radio */
			pf("GP%-2u %-5s %-3s %u%s", i, fn < 12 ? f[fn] : "-", oe >> i & 1 ? "out" : "in", in >> i & 1, i % 3 == 2 ? "\n" : "    ");
		}
		pc('\n'); return 0;
	}
	p = num(v[1], NULL);
	if (p > 28 || (p > 22 && p < 26)) { ps("gpio: pin must be 0-22 or 26-28\n"); return 1; }
	if (c > 2 && (v[2][0] == '0' || v[2][0] == '1')) {
		R32(SIO + (v[2][0] == '1' ? 0x18 : 0x20)) = 1u << p;
		R32(SIO + 0x38) = 1u << p;
		R32(PADS_BANK0 + 4 + p * 4) = 0x52;
		R32(IO_BANK0 + p * 8 + 4) = 5;
		return 0;
	}
	if (c > 2) {	/* in | up | down */
		R32(SIO + 0x40) = 1u << p;
		R32(PADS_BANK0 + 4 + p * 4) = 0x52 | (v[2][0] == 'u' ? 8 : v[2][0] == 'd' ? 4 : 0);
		R32(IO_BANK0 + p * 8 + 4) = 5;
		struct ts t = {0, 100000}; sys(NR_nanosleep, 1, 0, &t, 0);
	}
	pf("%u\n", R32(SIO + 4) >> p & 1);
	return 0;
}
static u32 adc(u32 ch)
{
	u32 i, n = 1000000, s = 0;
	R32(RESETS + CLRB) = 1;			/* release ADC from reset */
	while (!(R32(RESETS + 8) & 1) && n--) ;
	for (i = 0; i < 16; i++) {
		R32(ADC) = 1 | 2 | ch << 12;	/* EN | TS_EN | AINSEL */
		for (n = 100000; !(R32(ADC) & 1 << 8) && n; n--) ;
		R32(ADC + SETB) = 1 << 2;	/* START_ONCE */
		for (n = 100000; !(R32(ADC) & 1 << 8) && n; n--) ;
		s += R32(ADC + 4) & 4095;
	}
	return s / 16;
}
static int centi(void)	/* chip temperature in 1/100 C */
{
	/* T = 27 - (V - 0.706) / 0.001721, V = raw * 3.3 / 4096 */
	adc(4);			/* first burst settles the sensor */
	return 2700 - ((int)(adc(4) * 805664 / 1000) - 706000) * 100 / 1721;
}
int temp_main(int c, char **v)
{
	int t = centi(); (void)c; (void)v;
	pf("%s%d.%d C\n", t < 0 ? "-" : "", (t < 0 ? -t : t) / 100, (t < 0 ? -t : t) / 10 % 10);
	return 0;
}
int adc_main(int c, char **v)
{
	u32 ch = c > 1 ? num(v[1], NULL) : 99, r;
	if (ch > 2) { ps("usage: adc 0|1|2   (GP26, GP27, GP28)\n"); return 1; }
	R32(PADS_BANK0 + 4 + (26 + ch) * 4) = 0x80;	/* output off, input off, no pulls */
	r = adc(ch); pf("%u  %u mV\n", r, r * 3300 / 4096); return 0;
}
int peek_main(int c, char **v)
{
	u32 a, n = 1; if (c < 2) return fail("peek ADDR [COUNT]", 22);
	a = num(v[1], NULL) & ~3u; if (c > 2) n = num(v[2], NULL);
	for (; n--; a += 4) pf("%08x: %08x\n", a, R32(a));
	return 0;
}
int poke_main(int c, char **v)
{ if (c != 3) return fail("poke ADDR VALUE", 22); R32(num(v[1], NULL) & ~3u) = num(v[2], NULL); return 0; }
int led_main(int c, char **v)
{
	int r; if (c != 2) { ps("usage: led on|off|toggle\n"); return 1; }
	r = pico(!strcmp(v[1], "on") || v[1][0] == '1' ? "led 1" : v[1][0] == 't' ? "led t" : "led 0", NULL, 0);
	return r < 0 ? fail("led", r) : 0;
}
/* button [wait]: the BOOTSEL button, the only one on the board */
static int pressed(void) { char r[4]; long e = pico("button", r, 2); return e < 0 ? e : r[0] == '1'; }
int button_main(int c, char **v)
{
	int r = pressed(), armed = r == 0; struct ts t = { 0, 20000000 }; (void)v;
	if (r < 0) return fail("button", r);
	if (c < 2) { ps(r ? "pressed\n" : "released\n"); return !r; }
	while (!(armed && r > 0)) { sys(NR_nanosleep, 1, 0, &t, 0); if (!(r = pressed())) armed = 1; }
	return 0;
}
/* crash [stack|jump|write]: checks that a broken program cannot take the system down */
static int __attribute__((noinline)) deep(int n) { volatile char b[200]; b[n % 200] = n; return n > 100000 ? b[0] : deep(n + 1) + b[n % 200]; }
int crash_main(int c, char **v)
{
	if (c > 1 && v[1][0] == 's') return deep(1);
	if (c > 1 && v[1][0] == 'j') ((void (*)(void))0x60000001)();
	if (c > 1 && v[1][0] == 'w') R32(0x60000000) = 1;
	return R32(0x60000000);
}
int true_main(int c, char **v) { (void)c; (void)v; return 0; }
int false_main(int c, char **v) { (void)c; (void)v; return 1; }
int seq_main(int c, char **v)
{ u32 a = 1, b; if (c < 2) return 1; if (c > 2) a = num(v[1], NULL); for (b = num(v[c - 1], NULL); a <= b; a++) pf("%u\n", a); return 0; }
int test_main(int c, char **v)
{
	struct stat64 st; const char *o;
	if (v[0][strlen(v[0]) - 1] == '[') c--;
	if (c == 2) return !v[1][0];
	if (c == 3) { o = v[1];
		if (!strcmp(o, "-n")) return !v[2][0];
		if (!strcmp(o, "-z")) return !!v[2][0];
		if (sys(NR_stat64, v[2], &st) < 0) return 1;
		return !(o[1] == 'e' || (o[1] == 'd' && ISDIR(st.mode)) || (o[1] == 'f' && !ISDIR(st.mode)) || (o[1] == 's' && st.size)); }
	if (c == 4) { u32 a = num(v[1], NULL), b = num(v[3], NULL); o = v[2];
		if (!strcmp(o, "=")) return !!strcmp(v[1], v[3]);
		if (!strcmp(o, "!=")) return !strcmp(v[1], v[3]);
		if (!strcmp(o, "-eq")) return a != b;
		if (!strcmp(o, "-ne")) return a == b;
		if (!strcmp(o, "-lt")) return !(a < b);
		if (!strcmp(o, "-gt")) return !(a > b); }
	return 1;
}
int help_main(int c, char **v)
{
	const struct applet *a; (void)c; (void)v;
	ps("Shell: cd exit export set wait, | > >> < & ; && || $VAR $? $(..) * ? \"..\" '..' #\n       if CMD; then ..; else ..; fi    while CMD; do ..; done    for X in ..; do ..; done\n\n");
	for (a = applets; a->name; a++) { const char *n = APP_NAME(a), *h = n + strlen(n) + 1; if (*h != 1) pf("  %-10s %s\n", n, h); }
	return 0;
}
#include "io.c"
#include "scope.c"
#include "web.c"
#include "selftest.c"
int rx_main(int, char **), wifi_main(int, char **), passwd_main(int, char **), sshkey_main(int, char **), date_main(int, char **), df_main(int, char **), nc_main(int, char **), get_main(int, char **), edit_main(int, char **);
/* The table lives in flash: offsets instead of addresses, which would need fixing up in RAM. */
#define A(name, fn, help) extern int fn(int, char **); __asm__(".pushsection .rodata.applets,\"a\"\n.word 9f-., " #fn "-.\n.popsection\n.pushsection .rodata.names,\"a\"\n9: .asciz \"" name "\", \"" help "\"\n.popsection\n");
__asm__(".pushsection .rodata.applets,\"a\"\n.balign 4\n.global applets\napplets:\n.popsection\n");
A("sh", sh_main, "shell; sh FILE runs a script") A("help", help_main, "this list") A("ls", ls_main, "[-l] [PATH..]")
A("cat", cat_main, "[FILE..]") A("echo", echo_main, "[-n] TEXT") A("cp", cp_main, "FROM TO") A("mv", mv_main, "FROM TO")
A("rm", rm_main, "FILE..") A("mkdir", mkdir_main, "DIR..") A("rmdir", rmdir_main, "DIR..") A("touch", touch_main, "FILE..")
A("grep", grep_main, "[-i] [-v] TEXT [FILE]") A("head", head_main, "[-N] [FILE]") A("tail", tail_main, "[-N] [FILE]")
A("wc", wc_main, "[FILE]") A("hexdump", hexdump_main, "[FILE]") A("seq", seq_main, "[FROM] TO") A("ps", ps_main, "processes")
A("kill", kill_main, "[-SIG] PID") A("free", free_main, "memory") A("uptime", uptime_main, "") A("uname", uname_main, "[-a]")
A("dmesg", dmesg_main, "kernel log") A("mount", mount_main, "[-t TYPE DEV DIR]") A("umount", umount_main, "DIR")
A("sleep", sleep_main, "SECONDS (0.5 works)") A("clear", clear_main, "")
A("gpio", gpio_main, "all pins | PIN | PIN 0/1 | PIN in/up/down") A("adc", adc_main, "0|1|2 (GP26-28)")
A("pwm", pwm_main, "PIN HERTZ PERCENT | PIN servo DEGREES | PIN off")
A("i2c", i2c_main, "scan | read ADDR REG [N] | write ADDR BYTE..") A("scope", scope_main, "0|1|2 [RATE]  what GP26-28 see, drawn")
A("uart", uart_main, "BAUD [PIN]  serial port") A("temp", temp_main, "chip temperature") A("led", led_main, "on|off|toggle")
A("button", button_main, "[wait]  the BOOTSEL button")
A("peek", peek_main, "ADDR [COUNT] read registers") A("poke", poke_main, "ADDR VALUE")
A("img", img_main, "image processing; run it for the filters") A("rx", rx_main, "FILE SIZE  receive a file over USB")
A("edit", edit_main, "FILE  text editor") A("digit", digit_main, "FILE.pgm  recognize a handwritten digit")
A("wifi", wifi_main, "[scan | join NAME | on | off | forget]") A("passwd", passwd_main, "[off]  set the SSH password, turns SSH on")
A("sshkey", sshkey_main, "[add | del N]  log in with a key instead")
A("get", get_main, "http://HOST/PATH [FILE]  download") A("nc", nc_main, "HOST PORT  TCP connection")
A("web", web_main, "on|off  page with status, photo filters, digits") A("date", date_main, "Romanian time; TZ=0 date for UTC")
A("df", df_main, "space in /data") A("scp", scp_main, "copies files, run from the other computer") A("selftest", selftest_main, "checks the board: flash, RAM, clock, radio")
A("reboot", reboot_main, "[bootsel]") A("crash", crash_main, "\\001") A("true", true_main, "\\001")
A("false", false_main, "\\001") A("test", test_main, "\\001") A("[", test_main, "\\001")
__asm__(".pushsection .rodata.applets,\"a\"\n.word 0, 0\n.popsection\n");
