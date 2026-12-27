/* The jobs of picolyne/test/versus.lyne in C, with the same algorithms and the same kinds of numbers. They get their data
 * through pointers, as the functions of the other language do. kit/picobuild test/c/versus.c -o versus */
#include <stdio.h>
#include <pico.h>
#define JOB __attribute__((noinline))
JOB static int mandel(void) { int n = 0; for (int y = 0; y < 24; y++) for (int x = 0; x < 48; x++) { float cr = x / 16.0f - 2, ci = y / 12.0f - 1, a = 0, b = 0; int k = 0; while (k < 50) { float t = a * a - b * b + cr; b = 2 * a * b + ci; a = t; if (a * a + b * b > 4) break; k++; } n += k; } return n; }
JOB static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
JOB static int sieve(int *s) { int n = 0; for (int i = 2; i < 8192; i++) if (s[i]) { n++; for (int k = i + i; k < 8192; k += i) s[k] = 0; } return n; }
JOB static int bubble(int *l, int n) { for (int i = 0; i < n; i++) for (int j = 0; j < n - 1; j++) if (l[j] > l[j + 1]) { int t = l[j]; l[j] = l[j + 1]; l[j + 1] = t; } return l[0] + l[75] + l[149]; }
JOB static float total(const float *l, int n) { float t = 0; for (int i = 0; i < n; i++) t += l[i] * 0.5f; return t; }
JOB static float dot(const float *a, const float *b, int n) { float t = 0; for (int i = 0; i < n; i++) t += a[i] * b[i]; return t; }
JOB static int matrix(const int *a, const int *b, int *c) { for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) { int t = 0; for (int k = 0; k < 16; k++) t += a[i * 16 + k] * b[k * 16 + j]; c[i * 16 + j] = t; } return c[17]; }
JOB static int collatz(void) { int best = 0; for (int i = 1; i < 1000; i++) { int n = i, k = 0; while (n != 1) { n = n % 2 == 0 ? n / 2 : 3 * n + 1; k++; } if (k > best) best = k; } return best; }
JOB static int crc(const int *l, int n) { int c = 0xffff; for (int i = 0; i < n; i++) { c ^= l[i]; for (int b = 0; b < 8; b++) if (c & 1) c = c >> 1 ^ 0xa001; else c = c >> 1; } return c; }
JOB static int gcds(void) { int s = 0; for (int i = 1; i < 60; i++) for (int j = 1; j < 60; j++) { int a = i, b = j; while (b) { int t = a % b; a = b; b = t; } s += a; } return s; }
JOB static float smooth(const float *a, float *b, int n) { for (int i = 1; i < n - 1; i++) b[i] = (a[i - 1] + a[i] * 2 + a[i + 1]) / 4; return b[500]; }
static float f[2000], g[2000]; static int flags[8192], m[256], o[256], l[150];
#define T(name, kind, x) { unsigned t = micros(); __typeof__(x) r = (x); t = micros() - t; printf("%-8s %7u " kind "\n", name, t, r); }
int main(void)
{
	for (int i = 0; i < 2000; i++) f[i] = i * 0.25f, g[i] = i * 0.5f; for (int i = 0; i < 8192; i++) flags[i] = 1; for (int i = 0; i < 256; i++) m[i] = i % 17; for (int i = 0; i < 150; i++) l[i] = i * 7919 % 1009;
	T("mandel", "%d", mandel()) T("fib", "%d", fib(18)) T("sieve", "%d", sieve(flags)) T("bubble", "%d", bubble(l, 150)) T("total", "%g", total(f, 2000)) T("dot", "%g", dot(f, g, 2000)) T("matrix", "%d", matrix(m, m, o))
	T("collatz", "%d", collatz()) T("crc", "%d", crc(m, 256)) T("gcd", "%d", gcds()) T("smooth", "%g", smooth(f, g, 2000)) return 0;
}
