/* Runs user/img.c and user/digit.c on the PC over the MNIST test set, redrawn at other sizes:
 *   gcc -O2 -w -o /tmp/dh test/digit_host.c -lm && /tmp/dh MNIST_DIR [COUNT] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
static unsigned char pic[320 * 320 + 32]; static int plen, ppos; static char out[4096]; static int olen;
static long sys(long nr, ...)
{
	va_list a; va_start(a, nr); long x = va_arg(a, long), y = va_arg(a, long), z = va_arg(a, long); va_end(a);
	if (nr == 192) { static char pool[2][200000]; static int k; k = !k; memset(pool[k], 0, sizeof pool[k]); return (long)pool[k]; }
	if (nr == 3) { long n = z & 0xffffffff; if (n > plen - ppos) n = plen - ppos; memcpy((void *)y, pic + ppos, n); ppos += n; return n; }
	return 0;
}
#define sys(...) sys(__VA_ARGS__, 0L, 0L, 0L, 0L)
#define PICO_H
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef unsigned long long u64; typedef long long s64;
struct ts { s64 s, ns; };
#define NR_read 3
#define NR_write 4
#define NR_open 5
#define NR_ioctl 54
#define NR_mmap2 192
#define NR_clock_gettime 403
static char scratch[1920] __attribute__((aligned(8)));
#define pf(...) (olen += sprintf(out + olen, __VA_ARGS__))
#define ps(s) pf("%s", s)
#define pc(c) pf("%c", c)
#define flush()
#define num(s, e) atoi(s)
#define fail(w, e) (pf("%s: %d\n", w, (int)(e)), 1)

#include "../user/img.c"
int main(int c, char **v)
{
	char p[300]; static unsigned char im[784]; unsigned char lab; int n = c > 2 ? atoi(v[2]) : 10000, mode;
	for (mode = 0; mode < 4; mode++) {
		static const char *const name[] = { "28x28 originals", "140 px drawing", "photo-like: dark ink on gray paper, uneven light", "thin pen, off center, 320 px" };
		snprintf(p, 300, "%s/t10k-images-idx3-ubyte", v[1]); FILE *f = fopen(p, "rb"); snprintf(p, 300, "%s/t10k-labels-idx1-ubyte", v[1]); FILE *g = fopen(p, "rb");
		fseek(f, 16, 0); fseek(g, 8, 0); int ok = 0, none = 0; srand(1);
		for (int i = 0; i < n; i++) {
			fread(im, 1, 784, f); fread(&lab, 1, 1, g);
			int S = mode == 0 ? 28 : mode == 1 ? 140 : mode == 2 ? 200 : 320, D = mode == 3 ? 120 : S, ox = mode == 3 ? rand() % 200 : 0, oy = mode == 3 ? rand() % 200 : 0;
			plen = sprintf((char *)pic, "P5\n%d %d\n255\n", S, S); unsigned char *q = pic + plen; plen += S * S; ppos = 0;
			for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
				float u = (x - ox + .5f) * 28 / D - .5f, w = (y - oy + .5f) * 28 / D - .5f, r = 0; int a = floorf(u), b = floorf(w); u -= a; w -= b;
#define P(a, b) ((a) >= 0 && (b) >= 0 && (a) < 28 && (b) < 28 ? im[(b) * 28 + (a)] : 0)
				if (S == 28) r = im[y * 28 + x]; else r = (1 - w) * ((1 - u) * P(a, b) + u * P(a + 1, b)) + w * ((1 - u) * P(a, b + 1) + u * P(a + 1, b + 1));
				if (mode == 1) r = r > 110 ? 255 : 0;
				if (mode == 2) r = 190 + 30.f * x / S - 150 * r / 255 + rand() % 9;
				if (mode == 3) r = r > 200 ? 255 : 0;
				q[y * S + x] = r < 0 ? 0 : r;
			}
			olen = 0; char *av[] = { "digit", "-", NULL }; if (digit_main(2, av)) { none++; continue; }
			ok += atoi(out) == lab;
		}
		printf("%-52s %.2f%% right, %d not found\n", name[mode], ok * 100. / n, none); fclose(f); fclose(g);
	}
	olen = 0; ppos = 0; digit_main(2, (char *[]){ "digit", "-", 0 }); printf("last answer:\n%s", out); return 0;
}
