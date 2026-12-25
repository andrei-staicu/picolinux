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
static const char *const errs[] = { [1] = "not permitted", [2] = "no such file or directory",
	[3] = "no such process", [5] = "I/O error", [8] = "not executable", [9] = "bad descriptor",
	[10] = "no children", [11] = "try again", [12] = "out of memory", [13] = "permission denied",
	[16] = "busy", [17] = "already exists", [19] = "no such device", [20] = "not a directory",
	[21] = "is a directory", [22] = "invalid argument", [28] = "no space left",
	[30] = "read-only file system", [32] = "broken pipe", [38] = "not supported",
	[39] = "directory not empty" };
int fail(const char *what, long e)
{
	char b[8]; const char *m = NULL;
	flush();
	if (e < 0) e = -e;
	if (e < (long)(sizeof errs / sizeof *errs)) m = errs[e];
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
		if (!strcmp(a->name, n)) {
			int fg = 0;
			r = a->fn(argc, argv); flush();
			/* let the terminal take the last bytes before it is closed */
			if (sys(NR_ioctl, 1, 0x540f, &fg) >= 0 && fg == sys(132, 0)) sys(NR_ioctl, 1, 0x5409, 1);
			return r;
		}
	return fail(n, 2);
}
