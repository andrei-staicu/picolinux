/* The beginning of every program that is made with picobuild, and what the library in flash does not do alone. */
typedef unsigned int u32; typedef unsigned short u16; typedef __builtin_va_list va_list; typedef __SIZE_TYPE__ size_t;
#define ROM(i) (((void *const *)0x10160008)[i])
__attribute__((section(".state"), aligned(8))) char __state[640];
extern void (*__ctors[])(void), (*__ctors_end[])(void);
int main(int, char **, char **); void exit(int) __attribute__((noreturn));
/* The second and third word tell where the table is that puts the addresses into pairs of movw and movt, which the
 * kernel's loader does not know. This has to work before any address is right. */
__attribute__((naked, section(".start"))) void __first(void) { __asm__(".Lfirst: .word 0, 0, 0, 0\n.global _start\n.thumb_func\n_start: mov r0, sp\n mov r1, r10\n adr r2, .Lfirst\n bic r3, r0, #7\n mov sp, r3\n b __go\n"); }
static int run(int c, char **v, char **e)
{
	void (**f)(void); for (f = __ctors; f < __ctors_end; f++) if (*f) (*f)();
#ifdef NEWLIB
	{ extern char **environ; environ = e; } exit(main(c, v, e));
#else
	return main(c, v, e);
#endif
}
__attribute__((noreturn, used)) void __go(u32 *args, char *data, char *text)
{
	u32 *h = (u32 *)text, *t = (u32 *)(text + h[1]), n = h[2], end = h[3];
	for (; n--; t += 2) { u16 *p = (u16 *)(text + (t[0] & ~1u)); u32 v = (u32)(t[1] < end ? text + t[1] : data + t[1] - end); if (t[0] & 1) v >>= 16; p[0] = (p[0] & 0xfbf0) | (v >> 12 & 15) | (v >> 11 & 1) << 10; p[1] = (p[1] & 0x8f00) | (v >> 8 & 7) << 12 | (v & 255); }
	__asm__ volatile("dsb\n isb");
	{ register void *r0 __asm__("r0") = (void *)run; register u32 *r1 __asm__("r1") = args; register void *go __asm__("r2") = ROM(0); __asm__ volatile("ldr r9, =__state\n bx r2" : : "r"(r0), "r"(r1), "r"(go)); }
	__builtin_unreachable();
}
/* compilers call these by names of their own */
void *memcpy(void *, const void *, size_t), *memmove(void *, const void *, size_t), *memset(void *, int, size_t);
#define SAME(n, args, x) __attribute__((weak)) void n args { x; } __attribute__((weak)) void n##4 args { x; } __attribute__((weak)) void n##8 args { x; }
SAME(__aeabi_memcpy, (void *d, const void *s, size_t n), memcpy(d, s, n)) SAME(__aeabi_memmove, (void *d, const void *s, size_t n), memmove(d, s, n)) SAME(__aeabi_memset, (void *d, size_t n, int c), memset(d, c, n)) SAME(__aeabi_memclr, (void *d, size_t n), memset(d, 0, n))
__attribute__((naked)) long syscall(long nr, long a, long b, long c, long d, long e, long f)
{ __asm__("push {r4-r7, lr}\n mov r7, r0\n mov r0, r1\n mov r1, r2\n mov r2, r3\n ldr r3, [sp, #20]\n ldr r4, [sp, #24]\n ldr r5, [sp, #28]\n svc 0\n pop {r4-r7, lr}\n b __result"); }
#ifdef NEWLIB
extern int *__errno(void);
#include <sys/stat.h>
#include <sys/time.h>
#include <errno.h>
__attribute__((used)) long __result(long r) { if ((u32)r > 0xfffff000u) { errno = -r; return -1; } return r; }
#define SYS(n, a, b, c) syscall(n, (long)(a), (long)(b), (long)(c), 0, 0, 0)
void *malloc(size_t), *realloc(void *, size_t), *calloc(size_t, size_t); void free(void *); char *__env[1]; char **environ = __env;
void *_malloc_r(void *r, size_t n) { (void)r; return malloc(n); } void _free_r(void *r, void *p) { (void)r; free(p); } void *_realloc_r(void *r, void *p, size_t n) { (void)r; return realloc(p, n); } void *_calloc_r(void *r, size_t a, size_t b) { (void)r; return calloc(a, b); }
int _write(int f, const void *b, size_t n) { return SYS(4, f, b, n); } int _read(int f, void *b, size_t n) { return SYS(3, f, b, n); } int _close(int f) { return SYS(6, f, 0, 0); } int _lseek(int f, int o, int w) { return SYS(19, f, o, w); }
int _open(const char *p, int fl, int m) { return SYS(5, p, (fl & 3) | (fl & 0x200 ? 0100 : 0) | (fl & 0x400 ? 01000 : 0) | (fl & 8 ? 02000 : 0) | (fl & 0x800 ? 0200 : 0), m); } int _unlink(const char *p) { return SYS(10, p, 0, 0); } int _link(const char *a, const char *b) { return SYS(9, a, b, 0); }
static int fill(struct stat *s, u32 *k, long r) { if (r < 0) return -1; __builtin_memset(s, 0, sizeof *s); s->st_mode = k[4]; s->st_nlink = k[5]; s->st_size = k[12]; s->st_mtime = k[20]; s->st_ino = k[24]; s->st_blksize = 512; return 0; }
int _fstat(int f, struct stat *s) { u32 k[26]; return fill(s, k, SYS(197, f, k, 0)); } int _stat(const char *p, struct stat *s) { u32 k[26]; return fill(s, k, SYS(195, p, k, 0)); } int _isatty(int f) { u32 t[15]; return SYS(54, f, 0x5401, t) == 0; }
void _exit(int r) { for (;;) SYS(248, r, 0, 0); } int _getpid(void) { return SYS(20, 0, 0, 0); } int _kill(int p, int s) { return SYS(37, p, s, 0); } void *_sbrk(int n) { (void)n; errno = ENOMEM; return (void *)-1; }
int _gettimeofday(struct timeval *t, void *z) { long long k[2]; (void)z; SYS(403, 0, k, 0); t->tv_sec = k[0]; t->tv_usec = (int)k[1] / 1000; return 0; } int _times(void *b) { (void)b; return SYS(43, 0, 0, 0); }
void *__dso_handle; void __cxa_pure_virtual(void) { SYS(4, 2, "a pure virtual function was called\n", 35); _exit(134); } void _init(void) { } void _fini(void) { }
#else
int *__errno(void); __attribute__((used)) long __result(long r) { if ((u32)r > 0xfffff000u) { *__errno() = -r; return -1; } return r; }
void *__file(int); int vprintf64(const char *, va_list), vfprintf64(void *, const char *, va_list), vsnprintf64(char *, size_t, const char *, va_list), vsprintf64(char *, const char *, va_list);
#define VA(last, x) { va_list ap; int r; __builtin_va_start(ap, last); r = x; __builtin_va_end(ap); return r; }
int printf64(const char *m, ...) VA(m, vprintf64(m, ap)) int fprintf64(void *f, const char *m, ...) VA(m, vfprintf64(f, m, ap)) int sprintf64(char *b, const char *m, ...) VA(m, vsprintf64(b, m, ap)) int snprintf64(char *b, size_t n, const char *m, ...) VA(m, vsnprintf64(b, n, m, ap))
int printf(const char *m, ...) VA(m, vprintf64(m, ap)) int snprintf(char *b, size_t n, const char *m, ...) VA(m, vsnprintf64(b, n, m, ap))
int vsscanf64(const char *, const char *, va_list), vfscanf64(void *, const char *, va_list);
int sscanf64(const char *b, const char *m, ...) VA(m, vsscanf64(b, m, ap)) int fscanf64(void *f, const char *m, ...) VA(m, vfscanf64(f, m, ap)) int scanf64(const char *m, ...) VA(m, vfscanf64(__file(0), m, ap))
void *bsearch(const void *key, const void *v, size_t n, size_t s, int (*cmp)(const void *, const void *)) { const char *a = v; while (n) { size_t m = n / 2; int r = cmp(key, a + m * s); if (!r) return (void *)(a + m * s); if (r > 0) a += (m + 1) * s, n -= m + 1; else n = m; } return 0; }
#endif
