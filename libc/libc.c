/* A small C library in flash, shared by all programs that are made on the board (cc) or with the kit.
 * r9 points to the program's own state; nothing here is ever written, so one copy serves everybody. */
#include <stdarg.h>
#include <stddef.h>
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef long long s64; typedef unsigned long long u64;
#define EOF (-1)
struct file { int fd; u8 used, wr, eof, err, line, heap; short unget; u32 r, n, size; char *buf; };
struct block { u32 size; struct block *next; };		/* size with bit 0 set: in use; bit 1: pages of its own */
struct temp; struct list;
struct state { struct file f[3], *open; struct block *heap; char **env; char *tok; void (*fin[8])(void); int nfin, err; u32 seed; char out[256], small[64]; struct temp *temps; int rest, eof, argc; char **argv; int failed, catch, line_; char *why; int web, conn, taken, tty; char *path, *query, *heard; u32 nheard, uart, watch, high, fell, rose; int busy; struct list *queue; struct temp *late; char *file; u32 pages[8]; struct call *calls; struct port *ports; struct list *clients; int ncalls, leaves; struct scr *scr; };
_Static_assert(offsetof(struct state, failed) == 484, "FAILED in gen.c");
_Static_assert(sizeof(struct state) <= 640, "programs leave 640 bytes for it");
register struct state *S __asm__("r9");
#define E S->err
long syscall(long nr, long a, long b, long c, long d, long e, long f)
{
	register long r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c, r3 __asm__("r3") = d, r4 __asm__("r4") = e, r5 __asm__("r5") = f;
	__asm__ volatile("push {r7}\n mov r7, %1\n svc 0\n pop {r7}" : "+r"(r0) : "r"(nr), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory", "r12", "lr");
	if ((u32)r0 > 0xfffff000u) { E = -r0; return -1; }
	return r0;
}
#define SYS(n, a, b, c) syscall(n, (long)(a), (long)(b), (long)(c), 0, 0, 0)
int *__errno(void) { return &E; }
/* ---- memory and strings ---- */
#define FAST __attribute__((optimize("O2")))	/* what programs spend their time in; the rest is small */
FAST void *memcpy(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; if (!(((u32)a | (u32)b) & 3)) for (; n >= 4; n -= 4, a += 4, b += 4) *(u32 *)a = *(const u32 *)b; while (n--) *a++ = *b++; return d; }
void *memmove(void *d, const void *s, size_t n) { u8 *a = d; const u8 *b = s; if (a <= b || a >= b + n) return memcpy(d, s, n); while (n--) a[n] = b[n]; return d; }
FAST void *memset(void *d, int c, size_t n) { u8 *a = d; for (; n && (u32)a & 3; n--) *a++ = c; { u32 w = (u8)c * 0x01010101u; for (; n >= 4; n -= 4, a += 4) *(u32 *)a = w; } while (n--) *a++ = c; return d; }
int memcmp(const void *a, const void *b, size_t n) { const u8 *x = a, *y = b; for (; n--; x++, y++) if (*x != *y) return *x - *y; return 0; }
void *memchr(const void *s, int c, size_t n) { const u8 *p = s; for (; n--; p++) if (*p == (u8)c) return (void *)p; return NULL; }
FAST size_t strlen(const char *s) { const char *p = s; for (; (u32)p & 3; p++) if (!*p) return p - s; for (;; p += 4) { u32 w = *(const u32 *)p; if ((w - 0x01010101u) & ~w & 0x80808080u) break; } while (*p) p++; return p - s; }	/* a word at a time: it never crosses a page */
FAST int strcmp(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *(u8 *)a - *(u8 *)b; }
int strncmp(const char *a, const char *b, size_t n) { while (n && *a && *a == *b) a++, b++, n--; return n ? *(u8 *)a - *(u8 *)b : 0; }
int isupper(int c) { return c >= 'A' && c <= 'Z'; } int islower(int c) { return c >= 'a' && c <= 'z'; } int isalpha(int c) { return isupper(c) || islower(c); } int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalnum(int c) { return isalpha(c) || isdigit(c); } int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); } int isxdigit(int c) { return isdigit(c) || ((c | 32) >= 'a' && (c | 32) <= 'f'); } int isprint(int c) { return c >= 32 && c < 127; } int ispunct(int c) { return c > 32 && c < 127 && !isalnum(c); }
int toupper(int c) { return islower(c) ? c - 32 : c; } int tolower(int c) { return isupper(c) ? c + 32 : c; }
int strncasecmp(const char *a, const char *b, size_t n) { for (; n; n--, a++, b++) { int x = tolower((unsigned char)*a), y = tolower((unsigned char)*b); if (x != y || !x) return x - y; } return 0; }
int strcasecmp(const char *a, const char *b) { while (*a && tolower((u8)*a) == tolower((u8)*b)) a++, b++; return tolower((u8)*a) - tolower((u8)*b); }
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) ; return r; }
char *strncpy(char *d, const char *s, size_t n) { char *r = d; while (n && *s) *d++ = *s++, n--; while (n--) *d++ = 0; return r; }
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
char *strncat(char *d, const char *s, size_t n) { char *p = d + strlen(d); while (n-- && *s) *p++ = *s++; *p = 0; return d; }
char *strchr(const char *s, int c) { for (;; s++) { if (*s == (char)c) return (char *)s; if (!*s) return NULL; } }
char *strrchr(const char *s, int c) { const char *r = NULL; for (;; s++) { if (*s == (char)c) r = s; if (!*s) return (char *)r; } }
char *strstr(const char *a, const char *b) { size_t n = strlen(b); if (!n) return (char *)a; for (; *a; a++) if (*a == *b && !strncmp(a, b, n)) return (char *)a; return NULL; }
size_t strspn(const char *s, const char *a) { const char *p = s; while (*p && strchr(a, *p)) p++; return p - s; }
size_t strcspn(const char *s, const char *a) { const char *p = s; while (*p && !strchr(a, *p)) p++; return p - s; }
char *strtok(char *s, const char *sep) { char *e; if (!s) s = S->tok; if (!s) return NULL; s += strspn(s, sep); if (!*s) { S->tok = NULL; return NULL; } e = s + strcspn(s, sep); S->tok = *e ? e + 1 : NULL; *e = 0; return s; }
/* ---- the heap: first fit in pages from the system; big pieces get their own ---- */
static struct block *pages(u32 n) { long r = syscall(192, 0, n, 3, 0x22, -1, 0); return r == -1 ? NULL : (struct block *)r; }
FAST void *malloc(size_t n)
{
	struct block **p, *b, *r; if (n > 0x7ffff000) return NULL;
	n = (n + 8 + 7) & ~7u; if (n < 16) n = 16;
	if (n > 2048) { n = (n + 4095) & ~4095u; if (!(b = pages(n))) return NULL; b->size = n | 3; return (char *)b + 8; }
	for (;;) {
		for (p = &S->heap; (b = *p); p = &b->next) if (b->size >= n) {
			if (b->size - n >= 16) { r = (struct block *)((char *)b + n); r->size = b->size - n; r->next = b->next; *p = r; b->size = n; } else *p = b->next;
			b->size |= 1; return (char *)b + 8;
		}
		if (!(b = pages(4096))) return NULL;
		b->size = 4096 | 1; void free(void *); free((char *)b + 8);
	}
}
FAST void free(void *v)
{
	struct block *b = (struct block *)((char *)v - 8), **p, *q = NULL; if (!v) return;
	if (b->size & 2) { SYS(91, b, b->size & ~3u, 0); return; }
	b->size &= ~1u; for (p = &S->heap; *p && *p < b; p = &(*p)->next) q = *p;
	b->next = *p; *p = b; if (b->next && (char *)b + b->size == (char *)b->next) b->size += b->next->size, b->next = b->next->next;
	if (q && (char *)q + q->size == (char *)b) q->size += b->size, q->next = b->next;
}
void *calloc(size_t a, size_t b) { void *p; if (b && a > 0x7fffffffu / b) return NULL; p = malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void *realloc(void *v, size_t n) { u32 o; void *p; if (!v) return malloc(n); o = (((struct block *)((char *)v - 8))->size & ~3u) - 8; if (n <= o && n > o / 2) return v; if (!(p = malloc(n))) return NULL; memcpy(p, v, n < o ? n : o); free(v); return p; }
char *strdup(const char *s) { char *p = malloc(strlen(s) + 1); return p ? strcpy(p, s) : p; }
/* ---- files ---- */
int open(const char *p, int fl, int mode) { return SYS(5, p, fl, mode); } int close(int f) { return SYS(6, f, 0, 0); } int read(int f, void *b, size_t n) { return SYS(3, f, b, n); } int write(int f, const void *b, size_t n) { return SYS(4, f, b, n); }
int lseek(int f, int o, int w) { return SYS(19, f, o, w); } int unlink(const char *p) { return SYS(10, p, 0, 0); } int mkdir(const char *p, int m) { return SYS(39, p, m, 0); } int rmdir(const char *p) { return SYS(40, p, 0, 0); } int chdir(const char *p) { return SYS(12, p, 0, 0); }
char *getcwd(char *b, size_t n) { return SYS(183, b, n, 0) < 0 ? NULL : b; } int remove(const char *p) { return unlink(p) < 0 ? rmdir(p) : 0; } int rename(const char *a, const char *b) { return SYS(38, a, b, 0); }
int isatty(int f) { u32 t[15]; int e = E, r = SYS(54, f, 0x5401, t); E = e; return r == 0; } int ioctl(int f, u32 q, void *a) { return SYS(54, f, q, a); } int poll(void *p, u32 n, int ms) { return SYS(168, p, n, ms); } int getpid(void) { return SYS(20, 0, 0, 0); } int kill(int p, int s) { return SYS(37, p, s, 0); }
struct file *__file(int i) { return &S->f[i]; } int fileno(struct file *f) { return f->fd; } int feof(struct file *f) { return f->eof; } int ferror(struct file *f) { return f->err; } void clearerr(struct file *f) { f->eof = f->err = 0; }
static int drain(struct file *f) { u32 i = 0; int r; while (i < f->n) { r = write(f->fd, f->buf + i, f->n - i); if (r <= 0) { f->err = 1; f->n = 0; return EOF; } i += r; } f->n = 0; return 0; }
int fflush(struct file *f)
{
	int r = 0; if (!f) { for (f = S->open; f; f = *(struct file **)(f + 1)) r |= fflush(f); return r | fflush(&S->f[1]); }
	if (f->wr) return drain(f);
	if (f->r < f->n) lseek(f->fd, (int)(f->r - f->n), 1); f->r = f->n = 0; f->unget = 0; return 0;
}
static int ready(struct file *f, int wr) { if (f->wr != wr) { fflush(f); f->wr = wr; f->r = f->n = 0; } if (!f->buf) { if (!(f->buf = malloc(504))) return -1; f->size = 504; f->heap = 1; } return 0; }
int fgetc(struct file *f)
{
	int r; if (f->unget) { r = f->unget - 1; f->unget = 0; return r; }
	if (f->wr || !f->buf) if (ready(f, 0)) return EOF;
	if (f->r == f->n) { if (f == &S->f[0]) fflush(&S->f[1]); r = read(f->fd, f->buf, f->size); if (r <= 0) { if (r < 0) f->err = 1; else f->eof = 1; f->r = f->n = 0; return EOF; } f->n = r; f->r = 0; }
	return (u8)f->buf[f->r++];
}
int ungetc(int c, struct file *f) { if (c == EOF) return EOF; f->unget = (u8)c + 1; f->eof = 0; return c; }
int fputc(int c, struct file *f) { if (!f->wr || !f->buf) if (ready(f, 1)) return EOF; f->buf[f->n++] = c; if (f->n == f->size || f->line == 2 || (c == '\n' && f->line)) if (drain(f)) return EOF; return (u8)c; }
size_t fwrite(const void *p, size_t s, size_t n, struct file *f)
{
	const char *b = p; u32 t = s * n, i; if (t > 504 && !f->line) { if (ready(f, 1) || drain(f)) return 0; for (i = 0; i < t; ) { int r = write(f->fd, b + i, t - i); if (r <= 0) { f->err = 1; return i / s; } i += r; } return n; }
	for (i = 0; i < t; i++) if (fputc(b[i], f) == EOF) return i / s;
	return n;
}
size_t fread(void *p, size_t s, size_t n, struct file *f) { char *b = p; u32 t = s * n, i; int c; for (i = 0; i < t; i++) { if ((c = fgetc(f)) == EOF) return i / s; b[i] = c; } return n; }
char *fgets(char *b, int n, struct file *f) { int i = 0, c = 0; while (i < n - 1 && c != '\n' && (c = fgetc(f)) != EOF) b[i++] = c; if (!i) return NULL; b[i] = 0; return b; }
int fputs(const char *s, struct file *f) { while (*s) if (fputc(*s++, f) == EOF) return EOF; return 0; }
void fputs_err(const char *s) { write(2, s, strlen(s)); }
int putchar(int c) { return fputc(c, &S->f[1]); } int getchar(void) { return fgetc(&S->f[0]); } int puts(const char *s) { fputs(s, &S->f[1]); return putchar('\n') == EOF ? EOF : 0; }
struct file *fdopen(int fd, const char *m) { struct file *f = calloc(1, sizeof *f + 4); if (!f) return NULL; f->fd = fd; f->used = 1; f->wr = *m != 'r'; *(struct file **)(f + 1) = S->open; S->open = f; return f; }
struct file *fopen(const char *p, const char *m) { int plus = strchr(m, '+') != NULL, fd = open(p, *m == 'r' ? plus ? 2 : 0 : (plus ? 2 : 1) | 0100 | (*m == 'a' ? 02000 : 01000), 0666); struct file *f; if (fd < 0) return NULL; f = fdopen(fd, m); if (!f) close(fd); return f; }
int fclose(struct file *f) { struct file **p; int r = fflush(f) | close(f->fd); for (p = &S->open; *p; p = (struct file **)(*p + 1)) if (*p == f) { *p = *(struct file **)(f + 1); if (f->heap) free(f->buf); free(f); break; } return r; }
int fseek(struct file *f, int o, int w) { if (w == 1 && !f->wr) o -= f->n - f->r + !!f->unget; if (f->wr) drain(f); f->r = f->n = 0; f->unget = f->eof = 0; return lseek(f->fd, o, w) < 0 ? -1 : 0; }
int ftell(struct file *f) { int p = lseek(f->fd, 0, 1); return p < 0 ? p : f->wr ? p + (int)f->n : p - (int)(f->n - f->r) - !!f->unget; } void rewind(struct file *f) { fseek(f, 0, 0); f->err = 0; }
int setvbuf(struct file *f, char *b, int mode, size_t n) { (void)b; (void)n; f->line = mode; return 0; }
/* ---- printf ---- */
struct sink { struct file *f; char *b; u32 n, max; };
static void put(struct sink *s, int c) { if (s->f) fputc(c, s->f); else if (s->n + 1 < s->max) s->b[s->n] = c; s->n++; }
static u32 digits(char *e, u64 v, u32 base, int up) { char *p = e; do { u32 d; if (v >> 32) d = v % base, v /= base; else d = (u32)v % base, v = (u32)v / base; *--p = d < 10 ? '0' + d : (up ? 'A' : 'a') + d - 10; } while (v); return e - p; }
static u32 floating(char *b, double v, int prec, int c)	/* the digits without sign, %f %e %g; b has 64 */
{
	char *p = b, d[24], *q; int x = 0, i, n, g = (c | 32) == 'g'; u64 m; double t;
	if (v != v) { memcpy(b, "nan", 3); return 3; } if (v > 1.7e308) { memcpy(b, "inf", 3); return 3; }
	if (prec > 17) prec = 17;
	if (g && !prec) prec = 1;
	if ((c | 32) != 'f' || v >= 1e17) {
		if (v != 0) { while (v >= 1e16) v /= 1e8, x += 8; while (v >= 10) v /= 10, x++; while (v < 1e-7) v *= 1e8, x -= 8; while (v < 1) v *= 10, x--; }
		n = g ? prec - 1 : (c | 32) == 'f' ? 16 : prec; if (n > 16) n = 16; for (t = 1, i = 0; i < n; i++) t *= 10;
		m = (u64)(v * t + 0.5); if (m >= (u64)(t * 10)) m /= 10, x++;
		i = digits(d + 24, m, 10, 0); q = d + 24 - i;
		if (g && x >= -4 && x < prec) { int k; for (k = i; k > 1 && k > x + 1 && q[k - 1] == '0'; k--) ; if (x < 0) { *p++ = '0'; *p++ = '.'; for (n = -1; n > x; n--) *p++ = '0'; for (n = 0; n < k; n++) *p++ = q[n]; } else for (n = 0; n < k || n <= x; n++) { if (n == x + 1) *p++ = '.'; *p++ = n < i ? q[n] : '0'; } return p - b; }
		if ((c | 32) == 'f') { for (n = 0; n <= x && p < b + 44; n++) *p++ = n < i ? q[n] : '0'; if (prec) { *p++ = '.'; for (n = 0; n < prec; n++) *p++ = '0'; } return p - b; }
		if (g) while (i > 1 && q[i - 1] == '0') i--;
		*p++ = q[0]; if (i > 1) { *p++ = '.'; for (n = 1; n < i; n++) *p++ = q[n]; }
		*p++ = c == 'E' || c == 'G' ? 'E' : 'e'; *p++ = x < 0 ? '-' : '+'; if (x < 0) x = -x; if (x > 99) *p++ = '0' + x / 100; *p++ = '0' + x / 10 % 10; *p++ = '0' + x % 10; return p - b;
	}
	for (t = 1, i = 0; i < prec; i++) t *= 10;
	{ u64 w = (u64)v; double fr = (v - (double)w) * t; u64 f = (u64)fr; fr -= (double)f; if (fr > 0.5 || (fr == 0.5 && (prec ? f & 1 : w & 1))) f++; if (f >= (u64)t) f -= (u64)t, w++; i = digits(d + 24, w, 10, 0); memcpy(p, d + 24 - i, i); p += i; if (prec) { *p++ = '.'; i = digits(d + 24, f, 10, 0); for (n = prec - i; n-- > 0; ) *p++ = '0'; memcpy(p, d + 24 - i, i); p += i; } }
	return p - b;
}
static int format(struct sink *s, const char *f, va_list ap, int dbl)
{
	char b[68]; if (s->f) s->n = 0;
	for (; *f; f++) {
		int left = 0, zero = 0, alt = 0, w = 0, prec = -1, l = 0, n = 0, i, lead; char sign = 0; const char *t = b, *pre = "";
		if (*f != '%') { put(s, *f); continue; }
		for (f++; ; f++) if (*f == '-') left = 1; else if (*f == '0') zero = 1; else if (*f == '+') sign = '+'; else if (*f == ' ') { if (!sign) sign = ' '; } else if (*f == '#') alt = 1; else break;
		if (*f == '*') { w = va_arg(ap, int); if (w < 0) left = 1, w = -w; f++; } else while (isdigit(*f)) w = w * 10 + *f++ - '0';
		if (*f == '.') { prec = 0; if (*++f == '*') prec = va_arg(ap, int), f++; else while (isdigit(*f)) prec = prec * 10 + *f++ - '0'; }
		while (*f == 'l' || *f == 'h' || *f == 'z' || *f == 't' || *f == 'j') { if (*f == 'l') l++; f++; }
		switch (*f) {
		case 'd': case 'i': { s64 v = l > 1 ? va_arg(ap, s64) : va_arg(ap, int); if (v < 0) sign = '-', v = -v; n = digits(b + 68, v, 10, 0); t = b + 68 - n; if (prec == 0 && !v) n = 0; break; }
		case 'u': case 'x': case 'X': case 'o': case 'p': { u64 v; if (*f == 'p') l = 0, alt = 1; v = l > 1 ? va_arg(ap, u64) : va_arg(ap, u32); sign = 0; n = digits(b + 68, v, *f == 'u' ? 10 : *f == 'o' ? 8 : 16, *f == 'X'); t = b + 68 - n; if (alt && (v || *f == 'p') && *f != 'u') pre = *f == 'o' ? "0" : *f == 'X' ? "0X" : "0x"; if (prec == 0 && !v) n = 0; break; }
		case 'c': b[0] = va_arg(ap, int); n = 1; sign = 0; prec = -1; break;
		case 's': t = va_arg(ap, char *); if (!t) t = dbl & 2 ? "" : "(null)"; for (n = 0; (prec < 0 || n < prec) && t[n]; n++) ; sign = 0; prec = -1; zero = 0; break;
		case 'f': case 'F': case 'e': case 'E': case 'g': case 'G': case 'k': { double v; if (dbl & 1) v = va_arg(ap, double); else { union { u32 u; float f; } x; x.u = va_arg(ap, u32); v = x.f; } if (v < 0 || (v == 0 && 1 / v < 0)) sign = '-', v = -v; n = floating(b, v, prec < 0 ? 6 : prec, *f == 'k' ? 'g' : *f); prec = -1; if (*f == 'k') { for (i = 0; i < n && isdigit(b[i]); i++) ; if (i == n) b[n++] = '.', b[n++] = '0'; } break; }	/* %k is PicoLyne's: a fraction shows that it is one, 2.0 */
		case '%': put(s, '%'); continue;
		case 0: return s->n;
		default: put(s, '%'); put(s, *f); continue;
		}
		lead = prec > n ? prec - n : 0; if (prec >= 0) zero = 0;
		i = w - n - lead - !!sign - (int)strlen(pre); if (zero && !left) lead += i > 0 ? i : 0, i = 0;
		if (!left) for (; i > 0; i--) put(s, ' ');
		if (sign) put(s, sign);
		while (*pre) put(s, *pre++);
		while (lead-- > 0) put(s, '0');
		while (n--) put(s, *t++);
		for (; i > 0; i--) put(s, ' ');
	}
	if (!s->f && s->max) s->b[s->n < s->max ? s->n : s->max - 1] = 0;
	return s->n;
}
static int tofile(struct file *f, const char *m, va_list ap, int d) { struct sink s = { f, NULL, 0, 0 }; u8 line = f->line; int r; if (line == 2) f->line = 0; r = format(&s, m, ap, d); if (line == 2) f->line = 2, drain(f); return r; }
static int tomem(char *b, u32 n, const char *m, va_list ap, int d) { struct sink s = { NULL, b, 0, n }; return format(&s, m, ap, d); }
#define VA(x) { va_list ap; int r; va_start(ap, m); r = x; va_end(ap); return r; }
#define FAMILY(k, d) int printf##k(const char *m, ...) VA(tofile(&S->f[1], m, ap, d)) int fprintf##k(struct file *f, const char *m, ...) VA(tofile(f, m, ap, d)) \
	int sprintf##k(char *b, const char *m, ...) VA(tomem(b, ~0u, m, ap, d)) int snprintf##k(char *b, size_t n, const char *m, ...) VA(tomem(b, n, m, ap, d)) \
	int vprintf##k(const char *m, va_list ap) { return tofile(&S->f[1], m, ap, d); } int vfprintf##k(struct file *f, const char *m, va_list ap) { return tofile(f, m, ap, d); } \
	int vsprintf##k(char *b, const char *m, va_list ap) { return tomem(b, ~0u, m, ap, d); } int vsnprintf##k(char *b, size_t n, const char *m, va_list ap) { return tomem(b, n, m, ap, d); } \
	int sscanf##k(const char *b, const char *m, ...) VA(scan(NULL, b, m, ap, d)) int scanf##k(const char *m, ...) VA(scan(&S->f[0], NULL, m, ap, d)) int fscanf##k(struct file *f, const char *m, ...) VA(scan(f, NULL, m, ap, d))
/* ---- numbers from text ---- */
unsigned long strtoul(const char *s, char **end, int base)
{
	const char *p = s; u32 v = 0, d; int neg = 0, any = 0; while (isspace((u8)*p)) p++;
	if (*p == '-' || *p == '+') neg = *p++ == '-';
	if ((!base || base == 16) && p[0] == '0' && (p[1] | 32) == 'x' && isxdigit((u8)p[2])) p += 2, base = 16; else if (!base) base = *p == '0' ? 8 : 10;
	for (; isalnum((u8)*p); p++, any = 1) { d = isdigit(*p) ? *p - '0' : (*p | 32) - 'a' + 10; if (d >= (u32)base) break; v = v * base + d; }
	if (end) *end = (char *)(any ? p : s); return neg ? -v : v;
}
long strtol(const char *s, char **end, int base) { return strtoul(s, end, base); } int atoi(const char *s) { return strtoul(s, NULL, 10); } int abs(int a) { return a < 0 ? -a : a; }
double strtod64(const char *s, char **end)
{
	const char *p = s; double v = 0; int neg = 0, x = 0, any = 0, i; while (isspace((u8)*p)) p++;
	if (*p == '-' || *p == '+') neg = *p++ == '-';
	for (; isdigit((u8)*p); p++, any = 1) v = v * 10 + *p - '0'; if (*p == '.') for (p++; isdigit((u8)*p); p++, any = 1) v = v * 10 + *p - '0', x--;
	if (any && (*p | 32) == 'e' && (isdigit((u8)p[1]) || ((p[1] == '-' || p[1] == '+') && isdigit((u8)p[2])))) x += strtol(p + 1, (char **)&p, 10);
	if (x < 0) { double t = 1; for (i = x < -330 ? -330 : x; i; i++) { t *= 10; if (t > 1e300) v /= t, t = 1; } v /= t; } else for (i = x > 330 ? 330 : x; i; i--) v *= 10;
	if (end) *end = (char *)(any ? p : s); return neg ? -v : v;
}
float strtod32(const char *s, char **e) { return strtod64(s, e); } float atof32(const char *s) { return strtod64(s, NULL); } double atof64(const char *s) { return strtod64(s, NULL); }
static int scan(struct file *f, const char *b, const char *m, va_list ap, int dbl)
{
	int got = 0, c = 0, at = 0; char t[40];
#define NEXT (f ? fgetc(f) : b[at] ? (u8)b[at++] : EOF)
#define BACK(x) do { if ((x) != EOF) { if (f) ungetc(x, f); else at--; } } while (0)
	for (; *m; m++) {
		int w = 0, skip = 0, l = 0, h = 0, i = 0;
		if (isspace((u8)*m)) { while (isspace(c = NEXT)) ; BACK(c); continue; }
		if (*m != '%') { c = NEXT; if (c != (u8)*m) { BACK(c); return got; } continue; }
		if (*++m == '*') skip = 1, m++;
		while (isdigit(*m)) w = w * 10 + *m++ - '0';
		for (; *m == 'l' || *m == 'h'; m++) if (*m == 'l') l++; else h++;
		if (*m == '%') { c = NEXT; if (c != '%') return got; continue; }
		if (*m == 'n') { *va_arg(ap, int *) = at; continue; }
		if (*m != 'c' && *m != '[') { while (isspace(c = NEXT)) ; BACK(c); }
		if (*m == 'c' || *m == 's' || *m == '[') {
			char *o = skip ? NULL : va_arg(ap, char *); const char *set = m + 1; int not = 0; if (*m == '[') { if (*set == '^') not = 1, set++; m = set + 1; while (*m && *m != ']') m++; }
			if (!w) w = m[0] == 'c' && set == m + 1 ? 1 : 1 << 30;
			for (; i < w; i++) { c = NEXT; if (c == EOF) break; if (*m == 's' && isspace(c)) { BACK(c); break; } if (*m == ']') { const char *q; int in = 0; for (q = set; q < m; q++) if (q[1] == '-' && q + 2 < m) { if (c >= (u8)q[0] && c <= (u8)q[2]) in = 1; q += 2; } else if (c == (u8)*q) in = 1; if (in == not) { BACK(c); break; } } if (o) *o++ = c; }
			if (!i) return got || c != EOF ? got : EOF;
			if (o) { if (*m != 'c') *o = 0; got++; } continue;
		}
		if (!w || w > 39) w = 39;
		{ int fl = strchr("fegFEG", *m) != NULL, hex = *m == 'x' || *m == 'X' || *m == 'p' || *m == 'i'; while (i < w) { c = NEXT; if (c == EOF) break; if (isdigit(c) || ((c == '-' || c == '+') && (!i || (fl && (t[i - 1] | 32) == 'e'))) || (hex && (isxdigit(c) || (c | 32) == 'x')) || (fl && (c == '.' || (c | 32) == 'e'))) t[i++] = c; else { BACK(c); break; } } t[i] = 0; if (!i) return got || c != EOF ? got : EOF;
		  if (skip) continue; if (fl) { if (l && dbl) *va_arg(ap, double *) = strtod64(t, NULL); else *va_arg(ap, float *) = strtod64(t, NULL); } else { u32 v = strtoul(t, NULL, *m == 'd' || *m == 'u' ? 10 : *m == 'i' ? 0 : *m == 'o' ? 8 : 16); if (h > 1) *va_arg(ap, char *) = v; else if (h) *va_arg(ap, short *) = v; else *va_arg(ap, int *) = v; } got++; }
	}
	return got;
}
FAMILY(32, 0) FAMILY(64, 1)
int vsscanf64(const char *b, const char *m, va_list ap) { return scan(NULL, b, m, ap, 1); } int vfscanf64(struct file *f, const char *m, va_list ap) { return scan(f, NULL, m, ap, 1); }
/* ---- the rest ---- */
int rand(void) { S->seed = S->seed * 1103515245u + 12345; return (S->seed >> 1 ^ S->seed >> 16) & 0x7fffffff; } void srand(u32 s) { S->seed = s; }
void qsort(void *v, size_t n, size_t s, int (*cmp)(const void *, const void *))	/* heap sort: no recursion, no extra memory */
{
	char *a = v; u32 i, k, j, e; if (n < 2) return;
#define SWAP(x, y) do { char *p = a + (x) * s, *q = a + (y) * s, z; for (e = 0; e < s; e++) z = p[e], p[e] = q[e], q[e] = z; } while (0)
#define SINK(from, end) for (k = from; (j = 2 * k + 1) < (end); k = j) { if (j + 1 < (end) && cmp(a + j * s, a + (j + 1) * s) < 0) j++; if (cmp(a + k * s, a + j * s) >= 0) break; SWAP(k, j); }
	for (i = n / 2; i--; ) SINK(i, n)
	for (i = n - 1; i; i--) { SWAP(0, i); SINK(0, i) }
}
void *bsearch(const void *key, const void *v, size_t n, size_t s, int (*cmp)(const void *, const void *)) { const char *a = v; while (n) { size_t m = n / 2; int r = cmp(key, a + m * s); if (!r) return (void *)(a + m * s); if (r > 0) a += (m + 1) * s, n -= m + 1; else n = m; } return NULL; }
char *getenv(const char *n) { char **e; size_t l = strlen(n); for (e = S->env; *e; e++) if (!strncmp(*e, n, l) && (*e)[l] == '=') return *e + l + 1; return NULL; }
int atexit(void (*f)(void)) { if (S->nfin == 8) return -1; S->fin[S->nfin++] = f; return 0; }
void __attribute__((noreturn)) exit(int r) { while (S->nfin) S->fin[--S->nfin](); fflush(NULL); for (;;) SYS(248, r, 0, 0); }
void abort(void) { fflush(NULL); SYS(37, getpid(), 6, 0); exit(134); }
/* The messages lie in flash one behind the other: a byte with the number, the text, its 0. A table of pointers would be
 * easier to walk through, but it costs 4 more bytes for each message. */
#include "include/errno.h"
#undef errno
#define MESSAGES(X) \
	X(EPERM,     "Operation not permitted") \
	X(ENOENT,    "No such file or directory") \
	X(EINTR,     "Interrupted") \
	X(EIO,       "Input/output error") \
	X(EBADF,     "Bad file descriptor") \
	X(ENOMEM,    "Cannot allocate memory") \
	X(EACCES,    "Permission denied") \
	X(EEXIST,    "File exists") \
	X(ENOTDIR,   "Not a directory") \
	X(EISDIR,    "Is a directory") \
	X(EINVAL,    "Invalid argument") \
	X(ENOSPC,    "No space left on device") \
	X(EROFS,     "Read-only file system") \
	X(EPIPE,     "Broken pipe") \
	X(ENOTEMPTY, "Directory not empty")
#define FIELDS(number, text) char number_##number, text_##number[sizeof text];
#define VALUES(number, text) number, text,
static const struct { MESSAGES(FIELDS) char end; } messages = { MESSAGES(VALUES) 0 };

char *strerror(int e)
{
	const char *p;

	if (!e)
		return "Success";
	for (p = (const char *)&messages; *p; p += strlen(p) + 1)
		if (*p == e)
			return (char *)p + 1;
	snprintf32(S->small, 32, "Error %d", e);
	return S->small;
}

void perror(const char *s)
{
	if (s && *s) {
		fputs_err(s);
		fputs_err(": ");
	}
	fputs_err(strerror(E));
	fputs_err("\n");
}

void __assert(const char *f, int line, const char *x) { fflush(NULL); snprintf32(S->small, 64, "%s:%d: assertion failed: ", f, line); fputs_err(S->small); fputs_err(x); fputs_err("\n"); abort(); }
int system(const char *cmd)
{
	int st = 0, pid; const char *a[4]; a[0] = "sh"; a[1] = "-c"; a[2] = cmd; a[3] = NULL; fflush(NULL);
	__asm__ volatile("push {r7}\n movs r7, #190\n svc 0\n cbnz r0, 1f\n ldr r0, =2f\n mov r1, %1\n mov r2, %2\n movs r7, #11\n svc 0\n movs r0, #127\n movs r7, #1\n svc 0\n .align 2\n2: .asciz \"/bin/sh\"\n .align 2\n1: pop {r7}\n mov %0, r0" : "=r"(pid) : "r"(a), "r"(S->env) : "r0", "r1", "r2", "memory");
	if (pid < 0) return -1; while (syscall(114, pid, (long)&st, 0, 0, 0, 0) < 0 && E == 4) ; return st;
}
static u64 now(int c) { s64 t[2]; SYS(403, c, t, 0); return (u64)t[0] * 1000000 + (u32)t[1] / 1000; }
int time(int *p) { s64 t[2]; SYS(403, 0, t, 0); if (p) *p = t[0]; return t[0]; } u32 clock(void) { return now(2) / 1000; } u32 millis(void) { return now(1) / 1000; } u32 micros(void) { return now(1); }
int usleep(u32 us) { s64 t[2] = { us / 1000000, us % 1000000 * 1000 }; return syscall(407, 1, 0, (long)t, 0, 0, 0); } u32 sleep(u32 s) { s64 t[2] = { s, 0 }; syscall(407, 1, 0, (long)t, 0, 0, 0); return 0; }
void *signal(int s, void *h) { u32 a[5] = { (u32)h }, o[5]; if ((u32)h > 1) { E = 38; return (void *)-1; } return syscall(174, s, (long)a, (long)o, 8, 0, 0) < 0 ? (void *)-1 : (void *)o[0]; }
struct stat { u32 st_mode, st_size, st_mtime, st_ino, st_nlink; };
int stat_(const char *p, struct stat *s) { u32 k[26]; if (SYS(195, p, k, 0) < 0) return -1; s->st_mode = k[4]; s->st_nlink = k[5]; s->st_size = k[12]; s->st_mtime = k[20]; s->st_ino = k[24]; return 0; }
struct dirent { u32 d_ino; u8 d_type; char d_name[63]; }; struct dir { int fd; u32 at, n; struct dirent e; u64 b[64]; };
struct dir *opendir(const char *p) { int fd = open(p, 040000, 0); struct dir *d; if (fd < 0) return NULL; if ((d = calloc(1, sizeof *d))) d->fd = fd; else close(fd); return d; }
struct dirent *readdir(struct dir *d) { u8 *r; if (d->at >= d->n) { int n = SYS(217, d->fd, d->b, sizeof d->b); if (n <= 0) return NULL; d->n = n; d->at = 0; } r = (u8 *)d->b + d->at; d->at += r[16] | r[17] << 8; d->e.d_ino = *(u32 *)r; d->e.d_type = r[18]; strncpy(d->e.d_name, (char *)r + 19, 62); return &d->e; }
int closedir(struct dir *d) { int r = close(d->fd); free(d); return r; }
/* ---- the board ---- */
int pico(const char *q, char *r, int max) { int fd = open("/dev/pico", 2, 0), n; if (fd < 0) return -1; n = write(fd, q, strlen(q)); if (n >= 0 && r) { n = read(fd, r, max - 1); r[n > 0 ? n : 0] = 0; } close(fd); return n; }
/* calls to and from other computers: file descriptors as any other, for read, write, poll and close */
static int call_(int slot, int wait)	/* the terminal that stands for the call, without what terminals do; wait: until it is through, or refused */
{
	char tty[] = "/dev/hvc0", line[] = "line 0", r[16]; unsigned int t[16]; int fd, i; tty[8] = line[5] = slot; if ((fd = open(tty, 2 | 0400, 0)) < 0) return -1;
	ioctl(fd, 0x5401, t); t[0] = t[1] = t[3] = 0; ((unsigned char *)t)[17 + 5] = 0; ((unsigned char *)t)[17 + 6] = 1; ioctl(fd, 0x5402, t);
	for (i = 0; i < 100; i++) { if (pico(line, r, 16) < 0 || r[0] == 'f') break; if (r[0] != 'c' || r[1] == 'l') return fd; if (!wait) return fd; usleep(100000); }
	close(fd); return -1;
}
int net_connect(const char *host, int port) { char q[100], r[16]; if (snprintf32(q, 100, "dial %s %d", host, port) > 90 || pico(q, r, 16) < 0) return -1; return call_(r[0], 1); }
int net_accept(int port, char *who, int room, int ms)
{
	char q[32], r[40]; int fd; snprintf32(q, 32, ms < 0 ? "accept %d" : "accept %d %d", port, ms); r[0] = 0; if (pico(q, r, 40) < 0) return -1; if (!r[0]) return -2;
	if (who && room > 0) { int i; for (i = 0; i < room - 1 && r[2 + i]; i++) who[i] = r[2 + i]; who[i] = 0; } fd = call_(r[0], 0); return fd;
}
#define R(a) (*(volatile u32 *)(a))
void gpio_mode(int p, int m)	/* 0 in, 1 out, 2 in with pull-up, 3 in with pull-down */
{ if (p < 0 || p > 28 || (p > 22 && p < 26)) return; R(m == 1 ? 0xd0000038 : 0xd0000040) = 1u << p; R(0x40038004 + p * 4) = 0x52 | (m == 2 ? 8 : m == 3 ? 4 : 0); R(0x40028004 + p * 8) = 5; }
void gpio_write(int p, int v) { if (p >= 0 && p < 29) R(v ? 0xd0000018 : 0xd0000020) = 1u << p; } 
/* The first RP2350 (A2, erratum E9): an input with a pull-down that was high once stays at 2 V, because its input buffer leaks more than the resistor
   takes away. Without the buffer it falls, so that is switched off for a moment before such a pin is read. */
int gpio_read(int p) { if (p >= 0 && p < 29 && (p < 23 || p > 25)) { u32 a = 0x40038004 + p * 4, s; if ((R(a) & 0x4c) == 0x44 && !(R(0xd0000030) >> p & 1)) { R(a + 0x3000) = 0x40; s = R(0x400b0028); while (R(0x400b0028) - s < 10) ; R(a + 0x2000) = 0x40; s = R(0x400b0028); while (R(0x400b0028) - s < 2) ; } } return R(0xd0000004) >> p & 1; }
 void gpio_toggle(int p) { if (p >= 0 && p < 29) R(0xd0000028) = 1u << p; }
int adc_read(int ch)	/* 0..4095; 0 to 2 are GP26 to GP28, 4 is the chip's temperature */
{ u32 n = 1000000; if (ch == 4 && !(R(0x40000004) & 1)) ch = 8;	/* RP2350B */ R(0x40023000) = 1; while (!(R(0x40020008) & 1) && --n) ; if (ch >= 0 && ch < 3) R(0x40038004 + (26 + ch) * 4) = 0x80; R(0x400a0000) = 3 | ch << 12; for (n = 100000; !(R(0x400a0000) & 256) && n; n--) ; R(0x400a2000) = 4; for (n = 100000; !(R(0x400a0000) & 256) && n; n--) ; return R(0x400a0004) & 4095; }
void led(int on) { pico(on ? "led 1" : "led 0", NULL, 0); }
#include "../picolyne/src/runtime.c"
/* Every program begins here. args is what the system left on the stack. */
void __attribute__((noreturn)) __start(int (*main)(int, char **, char **), int *args)
{ char **v = (char **)args[1]; S->env = (char **)args[2]; S->argc = args[0]; S->argv = v; began(); exit(main(args[0], v, S->env)); }
