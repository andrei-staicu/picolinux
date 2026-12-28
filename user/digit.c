/* digit: finds one handwritten digit in a picture and recognizes it with a small
 * convolutional network. The weights stay in flash; it needs under 6 KB of RAM. */
#include "digit_net.h"
#define A 8
#define B 16
/* one 5x5, stride-2 filter over one map, added to out */
FAST static void filter(const u8 *in, int n, const signed char *k, int *out)
{
	int m = n / 2, x, y, i, j;
	for (y = 0; y < m; y++) for (x = 0; x < m; x++) {
		int i0 = x ? 0 : 2, i1 = 2 * x + 3 > n ? n - 2 * x + 2 : 5, s = 0;
		for (j = y ? 0 : 2; j < 5 && 2 * y + j - 2 < n; j++) {
			const u8 *p = in + (2 * y + j - 2) * n + 2 * x - 2; const signed char *w = k + j * 5;
			for (i = i0; i < i1; i++) s += p[i] * w[i];
		}
		*out++ += s;
	}
}
static int squash(int v, int m) { v = (int)(((s64)v * m + (1 << 19)) >> 20); return clamp(v); }
/* scores for the ten digits; m needs 1568 + 784 + 784 bytes */
FAST static void network(const u8 *x, u8 *m, int *score)
{
	u8 *a = m, *b = m + 1568; int *t = (int *)(m + 1568 + 784), i, j, c;
	for (i = 0; i < A; i++) {
		for (j = 0; j < 196; j++) t[j] = c1[i];
		filter(x, 28, q1 + i * 25, t);
		for (j = 0; j < 196; j++) a[i * 196 + j] = squash(t[j], M1);
	}
	for (i = 0; i < B; i++) {
		for (j = 0; j < 49; j++) t[j] = c2[i];
		for (c = 0; c < A; c++) filter(a + c * 196, 14, q2 + (i * A + c) * 25, t);
		for (j = 0; j < 49; j++) b[i * 49 + j] = squash(t[j], M2);
	}
	for (i = 0; i < 10; i++) for (score[i] = c3[i], j = 0; j < 784; j++) score[i] += q3[i * 784 + j] * b[j];
}
/* shared length of the source pixel [p, p + 20) and the output pixel [a, a + n) */
static int overlap(int p, int a, int n) { int l = p > a ? p : a, r = p + 20 < a + n ? p + 20 : a + n; return r - l; }
/* Isolates the digit and draws it the way the network has learned: light on dark,
 * 20 pixels tall or wide, centered on its mass in a 28x28 square. */
FAST static int isolate(u8 *o)
{
	u32 *h = (u32 *)(scratch + 2 * MAXW), n = W * H, i, edge = 0, ne = 0, x = 0, y = 0, x0 = W, y0 = H, x1 = 0, y1 = 0, lo, w, k, hi = 0, m = 0, mx = 0, my = 0, top = 0;
	for (i = 0; i < n; i++) if (i < W || i >= n - W || i % W == 0 || i % W == W - 1) edge += px[i], ne++;
	histogram(h); lo = otsu(h);	/* then halfway between the two classes */
	for (i = 0; i < 256; i++) if (i <= lo) x += h[i] * i, m += h[i]; else y += h[i] * i;
	lo = (x / (m + !m) + (m < n ? y / (n - m) : lo)) / 2; m = 0;
	if (edge / ne > lo) { for (i = 0; i < n; i++) px[i] = ~px[i]; lo = 255 - lo; }	/* ink on paper */
	for (i = 0; i < n; i++) if (px[i] > lo) {
		x = i % W; y = i / W; if (px[i] > hi) hi = px[i];
		x0 = x < x0 ? x : x0; x1 = x > x1 ? x : x1; y0 = y < y0 ? y : y0; y1 = y > y1 ? y : y1;
	}
	if (hi < 40 || x1 < x0 + 1 || y1 < y0 + 3) return -1;	/* nothing drawn */
	lo /= 2; w = x1 - x0 + 1; k = y1 - y0 + 1; n = w > k ? w : k;	/* n source pixels become 20 */
	memset(o, 0, 784);
	for (y = 0; y < 20; y++) for (x = 0; x < 20; x++) {	/* area average, in 1/20ths of a source pixel */
		int ax = (int)(x * n) - (int)(n - w) * 10, ay = (int)(y * n) - (int)(n - k) * 10, u, v; u32 sum = 0, line_;
		for (v = ay < 0 ? 0 : ay / 20; v < (int)k && v * 20 < ay + (int)n; v++) {
			for (line_ = 0, u = ax < 0 ? 0 : ax / 20; u < (int)w && u * 20 < ax + (int)n; u++) {
				int p = px[(y0 + v) * W + x0 + u];
				if (p > (int)lo) line_ += (p - lo) * overlap(u * 20, ax, n);
			}
			sum += line_ / n * overlap(v * 20, ay, n);
		}
		sum = sum / n * 255 / (hi - lo); o[(y + 4) * 28 + x + 4] = sum > 255 ? 255 : sum; if (sum > top) top = sum;
	}
	if (!top) return -1;
	for (y = 0; y < 20; y++) for (x = 0; x < 20; x++) {	/* thin pens come out pale: use the full range */
		u32 z = o[(y + 4) * 28 + x + 4] * 255 / top; if (z > 255) z = 255;
		o[(y + 4) * 28 + x + 4] = z; m += z; mx += z * x; my += z * y;
	}
	if (m) {	/* move the center of mass to the middle */
		int dx = (int)(m * 19 / 2 - mx) / (int)m, dy = (int)(m * 19 / 2 - my) / (int)m; u8 *t = (u8 *)h;
		dx = dx < -4 ? -4 : dx > 4 ? 4 : dx; dy = dy < -4 ? -4 : dy > 4 ? 4 : dy;
		memset(t, 0, 784);
		for (y = 4; y < 24; y++) for (x = 4; x < 24; x++) t[(y + dy) * 28 + x + dx] = o[y * 28 + x];
		memcpy(o, t, 784);
	}
	return 0;
}
int digit_main(int c, char **v)
{
	static const u16 e[] = { 1000, 607, 368, 223, 135, 82, 50, 30, 18, 11, 7, 4, 2, 2, 1 };	/* 1000 exp(-x/2) */
	int s[10], i, b = 0; u32 sum = 0, p[10], us; u8 *m; struct ts t0;
	if (c != 2) { ps("usage: digit FILE.pgm   (a picture of one handwritten digit)\n"); return 1; }
	if (!readpgm(v[1])) return 1;
	if (!(m = grab(4096))) return fail("digit", 12);
	sys(NR_clock_gettime, 1, &t0);
	if (isolate(m)) { ps("no digit found\n"); return 1; }
	network(m, m + 784, s);
	us = since(&t0);
	for (i = 1; i < 10; i++) if (s[i] > s[b]) b = i;
	for (i = 0; i < 10; i++) { u32 k = (u32)(s[b] - s[i]) / (SCORE / 2); sum += p[i] = k < 15 ? e[k] : 0; }
	pf("%d\n%u us\n", b, us);
	for (i = 0; i < 10; i++) pf("%d %u%%\n", i, (p[i] * 100 + sum / 2) / sum);
	return 0;
}
