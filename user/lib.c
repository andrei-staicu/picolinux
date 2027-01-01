#include "pico.h"
char **environ;
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *(u8 *)a - *(u8 *)b; }
int strncmp(const char *a, const char *b, size_t n)
{ while (n && *a && *a == *b) a++, b++, n--; return n ? *(u8 *)a - *(u8 *)b : 0; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return NULL; } }
char *strstr(const char *a, const char *b)
{ size_t n = strlen(b); for (; *a; a++) if (!strncmp(a, b, n)) return (char *)a; return n ? NULL : (char *)a; }
typedef struct { u32 a, b; } __attribute__((packed, may_alias)) pair;	/* the M33 takes words from any place */
void *memcpy(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; for (; n >= 8; n -= 8, a += 8, b += 8) *(pair *)a = *(const pair *)b; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{ u8 *a = d; const u8 *b = s; if (a <= b) return memcpy(d, s, n); while (n--) a[n] = b[n]; return d; }
void *memset(void *d, int c, size_t n) { u8 *a = d; u32 w = (u8)c * 0x01010101u; for (; n >= 8; n -= 8, a += 8) *(pair *)a = (pair){ w, w }; while (n--) *a++ = c; return d; }
int memcmp(const void *a, const void *b, size_t n)
{ const u8 *x = a, *y = b; for (; n--; x++, y++) if (*x != *y) return *x - *y; return 0; }
u32 num(const char *s, const char **end)
{
	u32 v = 0, base = 10, d;
	if (s[0] == '0' && (s[1] | 32) == 'x') base = 16, s += 2;
	for (;; s++) {
		if (*s >= '0' && *s <= '9') d = *s - '0';
		else if (base == 16 && (*s | 32) >= 'a' && (*s | 32) <= 'f') d = (*s | 32) - 'a' + 10;
		else break;
		v = v * base + d;
	}
	if (end) *end = s;
	return v;
}
/* A file in flash gets whole pages: each write is a record there, with a head of its own, and takes as long as 1 KB of data. */
int isfile(int fd) { struct stat64 st; return sys(197, fd, &st) >= 0 && ISREG(st.mode); }
static char *page4(void) { long m = sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0); return BADPTR(m) ? NULL : (char *)m; }
static char *gb; static u32 gn;
long tofile(int fd, const char *p, u32 n)	/* n bytes for this file; p NULL: that was all for now. 0, or what went wrong */
{
	long r; if (!p) { r = gn ? sys(NR_write, fd, gb, gn) : 0; n = gn; gn = 0; return r == (long)n ? 0 : r < 0 ? r : -28; }
	if (!gb && !(gb = page4())) return (r = sys(NR_write, fd, p, n)) == (long)n ? 0 : r < 0 ? r : -28;
	while (n) { u32 k = 4096 - gn; if (k > n) k = n; memcpy(gb + gn, p, k); gn += k; p += k; n -= k; if (gn == 4096 && (r = tofile(fd, NULL, 0))) return r; }
	return 0;
}
static char obuf_[192], *obuf = obuf_; static u32 on, osize = sizeof obuf_; static long oerr; u8 ofd = 1;
void flush(void)
{
	u32 i = 0; long r = 0;
	while (i < on && (r = sys(NR_write, ofd, obuf + i, on - i)) > 0) i += r;
	if (i < on && ofd == 1 && r != -32 && r != -4) oerr = r ? r : -28;
	on = 0;
}
static void full(void) { char *m; if (osize == sizeof obuf_ && ofd == 1 && isfile(1) && (m = page4())) memcpy(m, obuf, on), obuf = m, osize = 4096; else flush(); }
void pc(int c) { obuf[on++] = c; if (on == osize) full(); }
void ps(const char *s) { while (*s) pc(*s++); }
void pf(const char *f, ...)
{
	va_list ap; char b[12]; const char *s;
	va_start(ap, f);
	for (; *f; f++) {
		int left = 0, w = 0, n; char pad = ' ';
		if (*f != '%') { pc(*f); continue; }
		if (*++f == '-') left = 1, f++;
		if (*f == '0') pad = '0', f++;
		while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
		if (*f == 's') s = va_arg(ap, char *);
		else if (*f == 'c') b[0] = va_arg(ap, int), b[1] = 0, s = b;
		else if (*f == '%') b[0] = '%', b[1] = 0, s = b;
		else {
			u32 v = va_arg(ap, u32), base = *f == 'x' ? 16 : *f == 'o' ? 8 : 10, neg = 0;
			char *p = b + 11; *p = 0;
			if (*f == 'd' && (int)v < 0) neg = 1, v = -v;
			do *--p = "0123456789abcdef"[v % base]; while (v /= base);
			if (neg) *--p = '-';
			s = p;
		}
		n = w - (int)strlen(s);
		if (!left) while (n-- > 0) pc(pad);
		ps(s);
		if (left) while (n-- > 0) pc(' ');
	}
	va_end(ap);
}
/* One behind the other: a byte with the number, the text, its 0. A table of pointers would live in RAM. */
#define MESSAGES(X) \
	X(1, "Operation not permitted") \
	X(2, "No such file or directory") \
	X(3, "No such process") \
	X(4, "Interrupted") \
	X(5, "Input/output error") \
	X(8, "Exec format error") \
	X(9, "Bad file descriptor") \
	X(10, "No child processes") \
	X(11, "Resource temporarily unavailable") \
	X(12, "Cannot allocate memory") \
	X(13, "Permission denied") \
	X(16, "Device or resource busy") \
	X(17, "File exists") \
	X(18, "Invalid cross-device link") \
	X(19, "No such device") \
	X(20, "Not a directory") \
	X(21, "Is a directory") \
	X(22, "Invalid argument") \
	X(25, "Not a terminal") \
	X(28, "No space left on device") \
	X(30, "Read-only file system") \
	X(32, "Broken pipe") \
	X(36, "File name too long") \
	X(38, "Function not implemented") \
	X(39, "Directory not empty") \
	X(40, "Too many levels of symbolic links") \
	X(71, "Not an HTTP answer") \
	X(98, "Address already in use") \
	X(101, "Network is down (see wifi)") \
	X(104, "Connection reset by peer") \
	X(107, "Not connected any more") \
	X(110, "Connection timed out") \
	X(111, "Connection refused") \
	X(113, "Name or service not known") \
	X(127, "command not found")
#define FIELDS(number, text) char number_##number, text_##number[sizeof text];
#define VALUES(number, text) number, text,
static const struct { MESSAGES(FIELDS) char end; } messages = { MESSAGES(VALUES) 0 };
const char *me = "";
static void to2(const char *what, const char *a, const char *b)	/* one line for standard error, in one piece: dmesg makes a line of each */
{ u8 o = ofd; flush(); ofd = 2; if (*me && (!what || strcmp(me, what))) ps(me), ps(": "); if (what) ps(what), ps(": "); ps(a); ps(b); pc('\n'); flush(); ofd = o; }
int bad(const char *m) { to2(NULL, m, ""); return 1; }
int fail(const char *what, long e)
{
	char b[8]; const char *m = NULL;
	flush();
	if (e < 0) e = -e;
	for (const char *q = (const char *)&messages; *q; q += strlen(q) + 1)
		if (*q == e)
			m = q + 1;
	if (!m) { char *p = b + 7; *p = 0; do *--p = '0' + e % 10; while (e /= 10); m = p; }
	to2(what, m, "");
	return 1;
}
const struct applet *command(const char *n)
{ const struct applet *a; for (a = applets; a->name; a++) if (!strcmp(APP_NAME(a), n)) return a; return NULL; }
const char *helptext(const struct applet *a, const char **what)	/* the arguments, up to *what - 1; then what it does */
{
	const char *h = APP_NAME(a), *q; h += strlen(h) + 1; if (*h == 1) h++;
	for (*what = q = h; *q; q++) if (*q == '|') *what = q + 1;
	return h;
}
static void describe(void)
{
	const struct applet *a = command(me); const char *h, *w; if (!a) return;
	h = helptext(a, &w); pf("usage: %s ", me); while (h < w - 1) pc(*h++);
	pf("\n%s\n", w);
}
int usage(void) { flush(); ofd = 2; describe(); flush(); ofd = 1; return 1; }
static int longopt(const char *s, const char **e)	/* --all is -a and so on, where a command knows the letter; *e is where its name ends */
{
	static const char t[] = "aall\0rrecursive\0fforce\0vverbose\0iignore-case\0iinteractive\0hhuman-readable\0rreverse\0nnumeric-sort\0uunique\0ssummarize\0dmax-depth\0nlines\0cbytes\0ccount\0qquiet\0qsilent\0pparents\0vinvert-match\0nline-number\0wword-regexp\0lfiles-with-matches\0oonly-matching\0Eextended-regexp\0Ffixed-strings\0kkey\0tfield-separator\0dunpack\0ddecompress\0ddecode\0kkeep\0cstdout\0uutc\0Iiso-8601\0rreference\0ddate\0Vversion-sort\0aarchive\0ssymbolic\0iin-place\0nquiet\0directory\0uunified\0qbrief\0ccheck\0ooutput\0AAll\0Aalmost-all\0kkilobytes\0";
	const char *q; for (q = t; *q; q += strlen(q) + 1) { u32 l = strlen(q + 1); if (!strncmp(s, q + 1, l) && (!s[l] || s[l] == '=')) { *e = s + l; return *q; } } return 0;
}
static void forward(char **a, const char *set)	/* ls DIR -l: options that come late move to the front, with their values */
{
	static const char who[] = " ls ll cp mv rm mkdir ln cat grep egrep fgrep sort wc du df unzip file touch uniq tree gzip gunzip chown "; const char *w = who; char **p, **front = a; u32 l = strlen(me);
	while ((w = strstr(w, me)) && (w[-1] != ' ' || w[l] != ' ')) w++; if (!w) return;
	for (p = a; *p && strcmp(*p, "--"); p++) if (**p == '-' && (*p)[1]) {
		int two = 0; const char *q = *p + 1, *s; char *x = *p, *y = p[1]; for (; *q && *q != '-' && (s = strchr(set, *q)); q++) if (s[1] == ':') { two = !q[1] && y; break; }
		if (p != front) { memmove(front + 1 + two, front, (p - front) * sizeof *p); front[0] = x; if (two) front[1] = y; } front += 1 + two; p += two;
	}
}
u32 opts(int *c, char ***v, const char *set, const char **val)
{
	char **a = *v + 1; u32 got = 0; forward(a, set);
	for (; *a && a[0][0] == '-' && a[0][1]; a++) {
		const char *p = a[0] + 1, *q; int bit, k;
		if (*p == '-') { if (!p[1]) { a++; break; } if (!strncmp(p, "-color", 6) || !strncmp(p, "-time-st", 8) || !strncmp(p, "-group-d", 8)) continue; { int l = longopt(p + 1, &p); for (q = set, bit = k = 0; l && *q && *q != l; q++) { if (q[1] == ':') q++, k++; bit++; } if (!l || !*q || (q[1] == ':') != (*p == '=')) goto unknown; got |= 1u << bit; if (*p) val[k] = p + 1; continue; } }
		for (; *p; p++) {
			for (q = set, bit = k = 0; *q && *q != *p; q++) { if (q[1] == ':') q++, k++; bit++; }
			if (!*q || *p == ':') goto unknown;
			got |= 1u << bit;
			if (q[1] == ':') {
				if (p[1]) val[k] = p + 1; else if (a[1]) val[k] = *++a; else goto unknown;
				break;
			}
		}
		continue;
	unknown:
		to2(NULL, "unknown option ", a[0]); usage(); sys(NR_exit, 2);
	}
	*c -= a - *v; *v = a; return got;
}
int cmain(int argc, char **argv, char **envp)
{
	const char *n, *p; const struct applet *a; int r, fg = 0;
	environ = envp;
	if (argc < 1) return 127;
	for (n = p = argv[0]; *p; p++) if (*p == '/') n = p + 1;
	if (*n == '-') n++;
	me = n;
	if (!(a = command(n))) return fail(n, 127), 127;
	if (argc == 2 && argv[1][0] == '-' && argv[1][1] == '-' && strcmp(n, "echo") && strcmp(n, "test") && strcmp(n, "[")) {
		if (!strcmp(argv[1] + 2, "help")) { describe(); flush(); return 0; }
		if (!strcmp(argv[1] + 2, "version")) { pf("%s (PicoLinux %s)\n", me, VERSION); flush(); return 0; }
	}
	if (sys(201)) {	/* say it before the kernel does with a fault */
		static const char pins[] = "gpio\0adc\0pwm\0i2c\0oled\0uart\0temp\0peek\0poke\0scope\0"; const char *q; u32 g[8]; long i, k;
		for (q = pins; *q && strcmp(q, me); q += strlen(q) + 1) ;
		if (*q) { for (k = sys(205, 8, g), i = 0; i < k && g[i] != 997; i++) ; if (i >= k) return bad("only root and members of the group gpio may use the pins"); }
	}
	r = APP_RUN(a)(argc, argv); flush(); if (oerr) { long e = oerr; oerr = 0; fail("standard output", e); if (!r) r = 1; }
	/* let the terminal take the last bytes before it is closed */
	if (sys(NR_ioctl, 1, 0x540f, &fg) >= 0 && fg == sys(NR_getpgid, 0)) sys(NR_ioctl, 1, 0x5409, 1);
	return r;
}
int term(int fd, struct termios *t) { struct termios x; if (!t) t = &x; return sys(NR_ioctl, fd, 0x5401, t) >= 0 && t->l; }
u32 width(int fd) { u16 w[4] = { 0 }; if (!term(fd, NULL)) return 0; sys(NR_ioctl, fd, 0x5413, w); return w[1] ? w[1] : 80; }
const char *env(const char *n)
{ int i; u32 l = strlen(n); for (i = 0; environ[i]; i++) if (!strncmp(environ[i], n, l) && environ[i][l] == '=') return environ[i] + l + 1; return NULL; }
void nap(u32 ms) { struct ts t = { ms / 1000, ms % 1000 * 1000000 }; sys(NR_nanosleep, 1, 0, &t, 0); }
const char *whereis(const char *n, char *b)	/* where a command is, in $PATH; b has 120 bytes */
{
	const char *d; u32 k, l = strlen(n); struct stat64 st; if (strchr(n, '/')) return n;
	d = env("PATH"); for (d = d ? d : "/usr/local/bin:/bin"; *d; d += k + (d[k] == ':')) { for (k = 0; d[k] && d[k] != ':'; k++) ; if (k + l > 117) continue; memcpy(b, d, k); b[k] = '/'; memcpy(b + k + 1, n, l + 1); if (sys(NR_stat64, b, &st) >= 0 && ISREG(st.mode)) return b; }
	return n;
}
int run(char *const *argv)
{
	char path[120]; int st = 0, pid; volatile long err = 0; const char *n = argv[0];
	flush();
	n = whereis(n, path);
	if (!(pid = vfork())) { err = sys(NR_execve, n, argv, environ); sys(NR_exit, 127); }
	if (pid < 0) return fail("vfork", pid);
	while (sys(NR_wait4, pid, &st, 0, 0) == -4) ;
	if (err) return fail(argv[0], err == -2 ? 127 : err), 127;
	return st & 127 ? 128 + (st & 127) : st >> 8 & 255;
}
char *readall(int fd, u32 *len, u32 *room)
{
	u32 size = 4096, n = 0; long r; struct stat64 st; char *b;
	if (sys(197, fd, &st) >= 0 && ISREG(st.mode)) while (size < (u32)st.size + 1) size += 4096;	/* a known size is asked for at once */
	b = (char *)sys(NR_mmap2, 0, size, 3, 0x22, -1, 0);
	if (BADPTR(b)) return NULL;
	while ((r = sys(NR_read, fd, b + n, size - 1 - n)) > 0)
		if ((n += r) == size - 1) {
			char *m = (char *)sys(NR_mmap2, 0, size * 2, 3, 0x22, -1, 0);
			if (BADPTR(m)) { sys(NR_munmap, b, size); return NULL; }
			memcpy(m, b, n); sys(NR_munmap, b, size); b = m; size *= 2;
		}
	b[n] = 0; *len = n; if (room) *room = size; return b;
}
/* ---- time ---- */
u32 days(int y, int m, int d)	/* civil date to days since 1970 */
{
	u32 e, a, doe; if (m <= 2) y--, m += 12;
	e = y / 400; a = y - e * 400; doe = a * 365 + a / 4 - a / 100 + (153 * (m - 3) + 2) / 5 + d - 1;
	return e * 146097 + doe - 719468;
}
static void civil(u32 t, struct when *w)
{
	u32 z = t / 86400, e, doe, a, dy, mp;
	t %= 86400; w->h = t / 3600; w->mi = t / 60 % 60; w->s = t % 60; w->wd = (z + 4) % 7; dy = z;
	z += 719468; e = z / 146097; doe = z - e * 146097; a = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	z = doe - (365 * a + a / 4 - a / 100); mp = (5 * z + 2) / 153;
	w->d = z - (153 * mp + 2) / 5 + 1; w->mo = mp < 10 ? mp + 3 : mp - 9; w->y = a + e * 400 + (w->mo <= 2);
	w->yd = dy - days(w->y, 1, 1);
}
static const char *zname(const char *p, char *n)
{
	int q = *p == '<', k = 0; p += q;
	for (; *p && (q ? *p != '>' : (*p | 32) >= 'a' && (*p | 32) <= 'z'); p++) if (k < 7) n[k++] = *p;
	n[k] = 0; return p + (q && *p);
}
static const char *zoff(const char *p, int *o)	/* [+-]h[:m[:s]] */
{
	int neg = *p == '-', u = 3600; if (*p == '-' || *p == '+') p++;
	for (*o = 0; ; u /= 60, p++) { *o += num(p, &p) * u; if (*p != ':' || u == 1) break; }
	if (neg) *o = -*o;
	return p;
}
static const char *edge(const char *p, int y, int west, u32 *t)	/* ,Mmonth.week.day[/time] in the year y */
{
	int m, w, d, at = 7200; u32 first, day;
	if (p[0] != ',' || p[1] != 'M') { *t = 0; return p; }
	m = num(p + 2, &p); w = num(p + 1, &p); d = num(p + 1, &p); if (*p == '/') p = zoff(p + 1, &at);
	first = days(y, m, 1); day = first + (d + 7 - (first + 4) % 7) % 7 + (w - 1) * 7;
	while (day >= days(y + m / 12, m % 12 + 1, 1)) day -= 7;
	*t = day * 86400 + at + west; return p;
}
void when(u32 t, const char *p, struct when *w)
{
	int west = 0, dw; char dn[8]; u32 a, b;
	p = zname(p, w->zone); p = zoff(p, &west);
	if ((int)t < west) t = west;
	civil(t - west, w); w->off = -west;
	if (!*p || *p == ',') return;
	p = zname(p, dn); dw = west - 3600; if (*p && *p != ',') p = zoff(p, &dw);
	if (!*p) p = ",M3.2.0,M11.1.0";
	p = edge(p, w->y, west, &a); edge(p, w->y, dw, &b);
	if (a < b ? t >= a && t < b : t >= a || t < b) { civil(t - dw, w); w->off = -dw; memcpy(w->zone, dn, 8); }
}
/* The rule of a named zone, or with z NULL the names of all of them on the screen. In /usr/share/zones a line "/Europe"
 * comes before "Bucharest EET-2EEST,.."; where the rule is missing, it is the one of the line before. NULL: unknown */
const char *zone(const char *z, char *b)
{
	char in[64], name[48] = "", rule[64]; int fd = sys(NR_open, "/usr/share/zones", 0, 0); long r, j; u32 n = 0, k = 0, at = 0; int inrule = 0; if (fd < 0) return NULL; rule[0] = 0;	/* at: the length of the region */
	while ((r = sys(NR_read, fd, in, sizeof in)) > 0) for (j = 0; j < r; j++) {
		char c = in[j]; if (c == ' ') { inrule = 1; k = 0; continue; }
		if (c != '\n') { if (inrule) { if (k < 63) rule[k++] = c, rule[k] = 0; } else if (n == at && c == '/') n = at = 0, name[47] = 1; else if (n < 46) name[n++] = c; continue; }
		name[n] = 0; if (name[47] == 1) { name[n++] = '/'; at = n; name[47] = 0; } else { if (!z) pf("%s\n", name); else if (!strcmp(z, name)) { memcpy(b, rule, sizeof rule); sys(NR_close, fd); return b; } n = at; }
		inrule = 0;
	}
	sys(NR_close, fd); return NULL;
}
/* TZ, or /etc/TZ, holds a rule such as EET-2EEST,M3.5.0/3,M10.5.0/4 or a name such as Europe/Bucharest */
const char *tzrule(char *b)
{
	const char *z = env("TZ"); long n;
	if (z && *z == ':') z++;
	if (z && strchr(z, '/')) return (z = zone(z, b)) ? z : "UTC0";
	if (z && *z) return *z >= '0' && *z <= '9' ? "UTC0" : z;
	if ((n = load("/etc/TZ", b, 64)) <= 0) return "UTC0";
	while (n && b[n - 1] <= ' ') b[--n] = 0;
	return b;
}
void stamp(const char *f, u32 t, const struct when *w)
{
	static const char wd[] = "SunMonTueWedThuFriSat", mn[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	int i, o = w->off < 0 ? -w->off : w->off;
	for (; *f; f++) {
		if (*f != '%' || !f[1]) { pc(*f); continue; }
		switch (*++f) {
		case 'Y': pf("%d", w->y); break;
		case 'y': pf("%02d", w->y % 100); break;
		case 'm': pf("%02d", w->mo); break;
		case 'd': pf("%02d", w->d); break;
		case 'e': pf("%2d", w->d); break;
		case 'j': pf("%03d", w->yd + 1); break;
		case 'H': pf("%02d", w->h); break;
		case 'I': pf("%02d", (w->h + 11) % 12 + 1); break;
		case 'p': ps(w->h < 12 ? "AM" : "PM"); break;
		case 'M': pf("%02d", w->mi); break;
		case 'S': pf("%02d", w->s); break;
		case 's': pf("%u", t); break;
		case 'N': { struct ts n; sys(NR_clock_gettime, 0, &n); pf("%09u", (u32)n.ns); break; }
		case 'u': pf("%d", w->wd ? w->wd : 7); break;
		case 'w': pf("%d", w->wd); break;
		case 'a': for (i = 0; i < 3; i++) pc(wd[w->wd * 3 + i]); break;
		case 'b': case 'h': for (i = 0; i < 3; i++) pc(mn[w->mo * 3 - 3 + i]); break;
		case 'Z': ps(w->zone); break;
		case 'z': pf("%c%02d%02d", w->off < 0 ? '-' : '+', o / 3600, o / 60 % 60); break;
		case 'F': stamp("%Y-%m-%d", t, w); break;
		case 'T': stamp("%H:%M:%S", t, w); break;
		case 'R': stamp("%H:%M", t, w); break;
		case 'D': stamp("%m/%d/%y", t, w); break;
		case 'c': stamp("%a %b %e %T %Y", t, w); break;
		case 'n': pc('\n'); break;
		case 't': pc('\t'); break;
		case '%': pc('%'); break;
		default: pc('%'); pc(*f);
		}
	}
}
/* ---- names ---- */
int fits(const char *p, const char *s)	/* \1 stands for *, \2 for ? and \3 for the [ of a set */
{
	for (; *p; p++, s++) {
		if (*p == 1) { while (*p == 1) p++; for (; ; s++) { if (fits(p, s)) return 1; if (!*s) return 0; } }
		if (!*s) return 0;
		if (*p == 3) {
			const char *q = p + 1; int not = *q == '!' || *q == '^', hit = 0; q += not;
			do { if (!*q) break; if (q[1] == '-' && q[2] && q[2] != ']') { if (*s >= q[0] && *s <= q[2]) hit = 1; q += 3; } else if (*q++ == *s) hit = 1; } while (*q != ']');
			if (*q == ']') { if (hit == not) return 0; p = q; continue; }
			if (*s != '[') return 0;	/* it was no set */
			continue;
		}
		if (*p != 2 && *p != *s) return 0;
	}
	return !*s;
}
void globbed(char *p) { for (; *p; p++) if (*p == '*') *p = 1; else if (*p == '?') *p = 2; else if (*p == '[') *p = 3; }
const char ALL[] = "";
/* The first name after `prev` in alphabetical order that fits the pattern; hidden ones only on request. */
int nextname(const char *dir, const char *pat, const char *prev, char *out)
{
	long b[80], r, o; char last[NAMELEN]; int fd = sys(NR_open, dir, 0, 0), found = 0;
	if (fd < 0) return fd;
	memcpy(last, prev, strlen(prev) + 1);	/* prev and out may be the same */
	while ((r = sys(NR_getdents64, fd, b, sizeof b)) > 0)
		for (o = 0; o < r; ) {
			struct dirent64 *e = (void *)((char *)b + o); const char *n = e->name; o += e->reclen;
			if ((n[0] == '.' && !(pat == ALL ? n[1] && (n[1] != '.' || n[2]) : pat && pat[0] == '.')) || strlen(n) >= NAMELEN || (last[0] && strcmp(n, last) <= 0) || (found && strcmp(n, out) >= 0) || (pat && pat != ALL && !fits(pat, n))) continue;
			memcpy(out, n, strlen(n) + 1); found = 1;
		}
	sys(NR_close, fd); return found;
}
