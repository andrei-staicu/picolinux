/* Programs that read what others send: img and digit (the page hands them pictures), tar and gzip. See run.sh. */
#include "../../user/img.c"
int tar_main(int, char **); void *malloc(size_t); void *calloc(size_t, size_t); void free(void *); void abort(void); int printf(const char *, ...); int LLVMFuzzerInitialize(int *c, char ***v) { return 0; }
char scratch[1920]; u8 ofd = 1; const char *me = "tar"; char **environ;
static const u8 *in; static size_t left; static void *got[64]; static int ngot;
static void name_(const char *p) { const char *q = p; if (*p == '/') abort(); for (; *q; q++) if (q[0] == '.' && q[1] == '.' && (q == p || q[-1] == '/') && (!q[2] || q[2] == '/')) abort(); }	/* nothing outside of the folder is written */
long sys(long nr, ...)
{
	va_list a; long x, y, z; va_start(a, nr); x = va_arg(a, long); y = va_arg(a, long); z = va_arg(a, long); va_end(a);
	switch (nr) {
	case NR_read: { size_t n = z < left ? z : left; if (n > 700) n = 700; memcpy((void *)y, in, n); in += n; left -= n; return n; }
	case NR_write: { volatile u8 s = 0; for (; z--; y++) s ^= *(u8 *)y; return va_start(a, nr), va_arg(a, long), va_arg(a, long), va_arg(a, long); }
	case NR_mmap2: return ngot < 64 ? (long)(got[ngot++] = calloc(1, (u32)y)) : -12;
	case NR_open: name_((char *)x); return 5; case NR_mkdir: case NR_unlink: name_((char *)x); return 0; case NR_symlink: case NR_link: name_((char *)y); return 0;
	} return nr == NR_clock_gettime ? 0 : 0;
}
void flush(void) { } void pc(int c) { } void ps(const char *s) { size_t n = strlen(s); (void)n; } void pf(const char *s, ...) { } int bad(const char *s) { return 1; } int fail(const char *a, long e) { return 1; } int usage(void) { return 1; } int term(int fd, struct termios *t) { return 0; }
u32 num(const char *s, const char **e) { u32 v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + *s++ - '0'; if (e) *e = s; return v; }
const char *tzrule(char *b) { return "UTC0"; } void when(u32 t, const char *r, struct when *w) { memset(w, 0, sizeof *w); } void stamp(const char *f, u32 t, const struct when *w) { } char *readall(int fd, u32 *l, u32 *r) { return NULL; } int nextname(const char *a, const char *b, const char *c, char *d) { return 0; } const char ALL[] = ""; u32 opts(int *c, char ***v, const char *s, const char **a) { return 0; }
int LLVMFuzzerTestOneInput(const u8 *d, size_t n)
{
	static char *f[] = { "blur", "sharpen", "edges", "median", "emboss", "half", "invert", "flip", "equalize", "threshold" }; char *v[8] = { "x", "-" }; int i; if (n < 2) return 0; in = d + 2; left = n - 2;
	switch (d[0] & 3) {
	case 0: for (i = 0; i < 3; i++) v[2 + i] = f[(d[1] >> 2 * i) % 10]; v[5] = NULL; img_main(5, v); break;
	case 1: digit_main(2, v); break;
	case 2: v[1] = d[1] & 1 ? "x" : "tv"; tar_main(2, v); break;
	default: v[1] = "x"; v[2] = d[1] & 1 ? "a/b" : NULL; tar_main(d[1] & 1 ? 3 : 2, v); break;
	}
	while (ngot) free(got[--ngot]); return 0;
}
