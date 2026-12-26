#include "pico.h"
char **environ;
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *(u8 *)a - *(u8 *)b; }
int strncmp(const char *a, const char *b, size_t n)
{ while (n && *a && *a == *b) a++, b++, n--; return n ? *(u8 *)a - *(u8 *)b : 0; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return NULL; } }
char *strstr(const char *a, const char *b)
{ size_t n = strlen(b); for (; *a; a++) if (!strncmp(a, b, n)) return (char *)a; return n ? NULL : (char *)a; }
void *memcpy(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n)
{ u8 *a = d; const u8 *b = s; if (a <= b) return memcpy(d, s, n); while (n--) a[n] = b[n]; return d; }
void *memset(void *d, int c, size_t n) { u8 *a = d; while (n--) *a++ = c; return d; }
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
static char obuf[192]; static u32 on;
void flush(void)
{
	u32 i = 0; long r;
	while (i < on && (r = sys(NR_write, 1, obuf + i, on - i)) > 0) i += r;
	on = 0;
}
void pc(int c) { obuf[on++] = c; if (on == sizeof obuf) flush(); }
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
/* number in octal, text: one string, because a table of pointers would live in RAM */
static const char errs[] =
	"\001" "not permitted\0" "\002" "no such file or directory\0" "\003" "no such process\0"
	"\005" "I/O error\0" "\010" "not executable\0" "\011" "bad descriptor\0" "\012" "no children\0"
	"\013" "try again\0" "\014" "out of memory\0" "\015" "permission denied\0" "\020" "busy\0"
	"\021" "already exists\0" "\023" "no such device\0" "\024" "not a directory\0"
	"\025" "is a directory\0" "\026" "invalid argument\0" "\031" "needs a terminal\0"
	"\034" "no space left\0" "\036" "read-only file system\0" "\040" "broken pipe\0"
	"\044" "name too long\0" "\046" "not supported\0" "\047" "directory not empty\0"
	"\107" "not an HTTP answer\0" "\145" "the network is off, see wifi\0" "\150" "connection lost\0"
	"\156" "no answer\0" "\177" "unknown command, see help\0" "\157" "connection refused\0";
int fail(const char *what, long e)
{
	char b[8]; const char *m = NULL;
	flush();
	if (e < 0) e = -e;
	{ const char *q; for (q = errs; *q; q += strlen(q) + 1) if (*q == e) m = q + 1; }
	if (!m) { char *p = b + 7; *p = 0; do *--p = '0' + e % 10; while (e /= 10); m = p; }
	sys(NR_write, 2, what, strlen(what)); sys(NR_write, 2, ": ", 2);
	sys(NR_write, 2, m, strlen(m)); sys(NR_write, 2, "\n", 1);
	return 1;
}
int cmain(int argc, char **argv, char **envp)
{
	const char *n, *p; const struct applet *a; int r;
	environ = envp;
	if (argc < 1) return 127;
	for (n = p = argv[0]; *p; p++) if (*p == '/') n = p + 1;
	if (*n == '-') n++;
	for (a = applets; a->name; a++)
		if (!strcmp(APP_NAME(a), n)) {
			int fg = 0;
			r = APP_RUN(a)(argc, argv); flush();
			/* let the terminal take the last bytes before it is closed */
			if (sys(NR_ioctl, 1, 0x540f, &fg) >= 0 && fg == sys(132, 0)) sys(NR_ioctl, 1, 0x5409, 1);
			return r;
		}
	return fail(n, 2);
}
/* ---- names ---- */
static int fits(const char *p, const char *s)	/* \1 stands for *, \2 for ? */
{
	for (; *p; p++, s++) {
		if (*p == 1) { while (*p == 1) p++; for (; ; s++) { if (fits(p, s)) return 1; if (!*s) return 0; } }
		if (!*s || (*p != 2 && *p != *s)) return 0;
	}
	return !*s;
}
/* The first name after `prev` in alphabetical order that fits the pattern; hidden ones only on request. */
int nextname(const char *dir, const char *pat, const char *prev, char *out)
{
	long b[80], r, o; char last[NAMELEN]; int fd = sys(NR_open, dir, 0, 0), found = 0;
	if (fd < 0) return fd;
	memcpy(last, prev, strlen(prev) + 1);	/* prev and out may be the same */
	while ((r = sys(NR_getdents64, fd, b, sizeof b)) > 0)
		for (o = 0; o < r; ) {
			struct dirent64 *e = (void *)((char *)b + o); const char *n = e->name; o += e->reclen;
			if ((n[0] == '.' && !(pat && pat[0] == '.')) || strlen(n) >= NAMELEN || (last[0] && strcmp(n, last) <= 0) || (found && strcmp(n, out) >= 0) || (pat && !fits(pat, n))) continue;
			memcpy(out, n, strlen(n) + 1); found = 1;
		}
	sys(NR_close, fd); return found;
}
