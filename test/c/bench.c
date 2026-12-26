#include <stdio.h>
#include <pico.h>
#include <math.h>
static float re[256], im[256]; static int a[2000]; static unsigned char s[8192];
static void fft(int n) { int i, j = 0, k, m, l; for (i = 0; i < n - 1; i++) { if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } for (k = n >> 1; k <= j; k >>= 1) j -= k; j += k; } for (l = 2; l <= n; l <<= 1) { float w = -6.2831853f / l; for (k = 0; k < l / 2; k++) { float c = cosf(w * k), d = sinf(w * k); for (i = k; i < n; i += l) { m = i + l / 2; { float x = re[m] * c - im[m] * d, y = re[m] * d + im[m] * c; re[m] = re[i] - x; im[m] = im[i] - y; re[i] += x; im[i] += y; } } } } }
static int mandel(void) { int x, y, i, n = 0; for (y = 0; y < 24; y++) for (x = 0; x < 48; x++) { float cr = x / 16.0f - 2, ci = y / 12.0f - 1, a = 0, b = 0; for (i = 0; i < 50; i++) { float t = a * a - b * b + cr; b = 2 * a * b + ci; a = t; if (a * a + b * b > 4) break; } n += i; } return n; }
static int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
static int sieve(void) { int i, k, n = 0; for (i = 0; i < 8192; i++) s[i] = 1; for (i = 2; i < 8192; i++) if (s[i]) { n++; for (k = i + i; k < 8192; k += i) s[k] = 0; } return n; }
static int sort(void) { int i, j, t; unsigned r = 1; for (i = 0; i < 300; i++) r = r * 1103515245 + 12345, a[i] = r >> 16; for (i = 1; i < 300; i++) { t = a[i]; for (j = i; j > 0 && a[j - 1] > t; j--) a[j] = a[j - 1]; a[j] = t; } return a[150]; }
#define T(name, x) { unsigned t = micros(); int r = (x); t = micros() - t; printf("%-8s %6u us  %d\n", name, t, r); }
int main(void) { int i; for (i = 0; i < 256; i++) re[i] = sinf(i * 0.3f), im[i] = 0; T("mandel", mandel()) T("fft", (fft(256), (int)(re[12] * 100))) T("fib 18", fib(18)) T("sieve", sieve()) T("sort", sort()) return 0; }
