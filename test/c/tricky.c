#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <assert.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#define F(x) (x + 1)
#define G F(F(1))
#define EMPTY
#define SWAP(T, a, b) do { T t_ = a; a = b; b = t_; } while (0)
#define foreach(i, n) for (int i = 0; i < (n); i++)
#define V(...) sum((int[]){ __VA_ARGS__ }, sizeof((int[]){ __VA_ARGS__ }) / sizeof(int))
#ifndef __PICOLINUX__
#endif
typedef unsigned char byte; typedef struct tree tree; struct tree { tree *l, *r; int k; };
typedef struct { struct { int a, b; }; union { int c; byte d[4]; }; int arr[2][2]; } deep;
struct ops { const char *name; int (*fn)(int); struct { int lo, hi; } range[2]; };
enum { A = 1 << 3, B = A | 1, C = sizeof(int) * 2, D = -1 };
static int dbl(int x) { return x * 2; } static int neg(int x) { return -x; }
static const struct ops all[] = { { "dbl", dbl, { { 1, 2 }, { 3, 4 } } }, { .fn = neg, .name = "neg", .range[1] = { 7, 8 } }, { 0 } };
int obj = 5;
#define obj obj + 1
int matrix[][3] = { 1, 2, 3, 4, 5, 6 }; char words[][6] = { "one", "two", "three" }; int *ptrs[] = { &matrix[1][0], matrix[0] + 2, NULL }; const char *const *pp; void (*nothing)(void); extern int later; float half = 1 / 2.0;
static int sum(int *a, int n) { int s = 0; while (n) s += a[--n]; return s; }
static tree *insert(tree *t, int k) { if (!t) { t = calloc(1, sizeof(*t)); t->k = k; } else if (k < t->k) t->l = insert(t->l, k); else t->r = insert(t->r, k); return t; }
static void walk(const tree *t, int depth) { if (!t) return; walk(t->l, depth + 1); printf("%*d", depth + 2, t->k); walk(t->r, depth + 1); }
static int duff(char *to, const char *from, int count) { int n = (count + 3) / 4, k = 0; switch (count % 4) { case 0: do { *to++ = *from++; k++; case 3: *to++ = *from++; k++; case 2: *to++ = *from++; k++; case 1: *to++ = *from++; k++; } while (--n > 0); } return k; }
static int apply(int (*f)(int), int x) { return f(x); } static int gcd(int a, int b) { return b ? gcd(b, a % b) : a; }
static int six(char a, short b, unsigned char c, float d, int e, short f) { return a + b * 10 + c * 100 + (int)(d * 1000) + e * 10000 + f * 100000; }
int later = 77; static int fwd(int); int odd(int n); int even(int n) { return n ? odd(n - 1) : 1; } int odd(int n) { return n ? even(n - 1) : 0; }
void fill(int m[][3], int rows) { foreach (i, rows) foreach (j, 3) m[i][j] = i * j; }
int main(void)
{
	deep d = { { 1, 2 }, { 0x01020304 }, { { 5, 6 }, { 7, 8 } } }, e; char b1[20], b2[20] = "0123456789"; tree *t = NULL; int x = 3, y = 4, m[2][3], *q; static const int primes[] = { 2, 3, 5, 7 }; char c = 'x'; unsigned bits = 0; FILE *f; struct stat st; DIR *dir; struct dirent *de; const char *s = "a\x41\101\\\?"; long int l = 5L; unsigned short us = 65535; short int si = -3;
	printf("%d %d %d %d %d\n", G, V(1, 2, 3), (obj) EMPTY, A + B, C - D); SWAP(int, x, y); printf("%d %d %s %d\n", x, y, s, (int)sizeof "abc");
	e = d; e.arr[1][0] = 70; printf("%d %d %d %d %d %d\n", e.a, e.d[0], e.d[3], e.arr[1][0], d.arr[1][0], (int)sizeof e); printf("%d %d %s %d %d\n", all[0].fn(21), apply(all[1].fn, 5), all[1].name, all[1].range[1].hi, all[1].range[0].lo);
	printf("%s %s %d %d %d %d\n", words[2], words[1] + 1, *ptrs[0], *ptrs[1], ptrs[2] == NULL, (int)(sizeof matrix / sizeof matrix[0])); { int k[] = { 50, 30, 70, 20, 40, 60, 80 }; foreach (i, 7) t = insert(t, k[i]); } walk(t, 0); puts("");
	printf("%d %.10s\n", duff(b1, b2, 10), (b1[10] = 0, b1)); printf("%d %d %d\n", six(1, 2, 3, 4.5, 5, 6), gcd(1071, 462), even(10)); fill(m, 2); q = &m[1][2]; printf("%d %d %d\n", *q, q[-1], (int)(q - m[0]));
	bits |= 1u << 31; bits >>= 3; printf("%u %d %d %d\n", bits, us + 1, (unsigned short)(us + 1), si >> 1); printf("%d %d %d\n", c == 'x' ? x > y ? 1 : 2 : 3, primes[x & 3], !primes[0]); x = y = 7; x += y -= 2; printf("%d %d %ld\n", x, y, l);
	f = fopen("/tmp/tricky.txt", "w"); fprintf(f, "%d %s\n%x\n", 42, "word", 255); fclose(f); f = fopen("/tmp/tricky.txt", "r"); { int a, h; char w[10]; printf("%d ", fscanf(f, "%d %9s %x", &a, w, &h)); printf("%d %s %d\n", a, w, h); } rewind(f); while (fgets(b1, sizeof b1, f)) printf("<%s>", strtok(b1, "\n")); printf("%d\n", feof(f)); fseek(f, 3, SEEK_SET); c = fgetc(f); printf("%c %ld\n", c, (long)ftell(f)); c = 'x'; fclose(f);
	f = fopen("/nope", "r"); printf("%d %d %s\n", f == NULL, errno == ENOENT, strerror(errno)); stat("/tmp/tricky.txt", &st); printf("%d %d\n", (int)st.st_size, S_ISREG(st.st_mode)); mkdir("/tmp/trdir", 0755); close(open("/tmp/trdir/file", O_CREAT | O_WRONLY, 0644)); dir = opendir("/tmp/trdir"); while ((de = readdir(dir))) if (de->d_name[0] != '.') puts(de->d_name); closedir(dir); unlink("/tmp/trdir/file"); rmdir("/tmp/trdir"); remove("/tmp/tricky.txt");
	{ int v[3] = { [1] = 5 }, i, j; for (i = 0, j = 2; i < j; i++, j--) SWAP(int, v[i], v[j]); printf("%d %d %d\n", v[0], v[1], v[2]); } { struct tree z = { .k = 9 }, *pz = &z; pz->k++; ++pz->k; (*pz).k *= 2; printf("%d %d\n", z.k, z.l == 0); } printf("%d\n", fwd(3)); printf("%.2f %.1f %d\n", half, 7 / 2 + 0.5, (int)3.99f); { char *e; long v = strtol("  -0x1Fz", &e, 0); printf("%ld %s %.3f\n", v, e, atof("3.14159")); }
	assert(x == 12); { unsigned char *u = (unsigned char *)&bits; printf("%d\n", u[3]); } for (;;) { if (++x > 20) break; if (x % 2) continue; printf("%d,", x); } puts(""); goto end; printf("never\n");
end:	fflush(stdout); system("echo from the shell"); return strcmp("a", "b") < 0 ? 3 : 4;
}
static int fwd(int n) { int i, s = 0; for (i = n; i--; ) { switch (i) { case 2: s += 100; continue; case 1: s += 10; break; default: s++; } s *= 2; } return s; }
