/* img: grayscale image processing that fits in the RAM of a microcontroller.
 * Filters run in place, keeping only two source rows aside. */
#include "pico.h"
#define MAXW 320
#define FAST	/* -O2 for the inner loops would cost every process 120 bytes: the compiler then keeps an address in RAM for each text of this file */
static u32 W, H; static u8 *px;
int img_raw;				/* always write the PGM, even to a terminal */
static u8 *const r0 = (u8 *)scratch, *const r1 = (u8 *)scratch + MAXW;	/* unmodified rows y-1, y */

static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void *grab(u32 n)
{ long r = sys(NR_mmap2, 0, n, 3, 0x22, -1, 0); return (u32)r > 0xfffff000u ? NULL : (void *)r; }
static int isq(int v) { int r = 0, b = 1 << 20; while (b > v) b >>= 2; while (b) { if (v >= r + b) v -= r + b, r = (r >> 1) + b; else r >>= 1; b >>= 2; } return r; }

enum { BLUR, SHARPEN, EDGES, MEDIAN, EMBOSS };
FAST static void conv(int op)
{
	u32 x, y;
	memcpy(r0, px, W); memcpy(r1, px, W);
	for (y = 0; y < H; y++) {
		u8 *row = px + y * W, *n = y + 1 < H ? row + W : r1;
		for (x = 0; x < W; x++) {
			u32 l = x ? x - 1 : 0, r = x + 1 < W ? x + 1 : x; int v;
			int a = r0[l], b = r0[x], c = r0[r], d = r1[l], e = r1[x], f = r1[r], g = n[l], h = n[x], i = n[r];
			if (op == BLUR) v = (a + 2 * b + c + 2 * d + 4 * e + 2 * f + g + 2 * h + i + 8) / 16;
			else if (op == SHARPEN) v = 5 * e - b - d - f - h;
			else if (op == EMBOSS) v = 128 + (i + h + f - a - b - d) / 2;
			else if (op == EDGES) { int gx = c + 2 * f + i - a - 2 * d - g, gy = g + 2 * h + i - a - 2 * b - c; v = isq(gx * gx + gy * gy); }
			else { int s[9] = { a, b, c, d, e, f, g, h, i }, j, k, t;
				for (j = 0; j < 5; j++) for (k = j + 1; k < 9; k++) if (s[k] < s[j]) t = s[j], s[j] = s[k], s[k] = t;
				v = s[4]; }
			row[x] = clamp(v);
		}
		memcpy(r0, r1, W);
		if (y + 1 < H) memcpy(r1, row + W, W);
	}
}
static void histogram(u32 *h) { u32 i; memset(h, 0, 1024); for (i = 0; i < W * H; i++) h[px[i]]++; }
static int otsu(u32 *h)
{
	u32 n = W * H, w = 0, i, best = 128; u64 sum = 0, sb = 0, top = 0;
	for (i = 0; i < 256; i++) sum += (u64)i * h[i];
	for (i = 0; i < 256; i++) {
		w += h[i]; if (!w) continue; if (w == n) break;
		sb += (u64)i * h[i];
		{ int mb = (u32)sb / w, mf = (u32)(sum - sb) / (n - w); u64 v = (u64)w * (n - w) * (u32)((mf - mb) * (mf - mb)); if (v > top) top = v, best = i; }
	}
	return best;
}
static void half(void)
{
	u32 x, y, w = W / 2, h = H / 2;
	for (y = 0; y < h; y++) for (x = 0; x < w; x++) { u8 *s = px + 2 * y * W + 2 * x; px[y * w + x] = (s[0] + s[1] + s[W] + s[W + 1] + 2) / 4; }
	W = w; H = h;
}
static int apply(char **v)	/* extra arguments used, or -1 */
{
	const char *o = v[0]; u32 *h = (u32 *)(scratch + 2 * MAXW), i, n = W * H; int t;
	if (!strcmp(o, "blur")) conv(BLUR);
	else if (!strcmp(o, "sharpen")) conv(SHARPEN);
	else if (!strcmp(o, "edges")) conv(EDGES);
	else if (!strcmp(o, "median")) conv(MEDIAN);
	else if (!strcmp(o, "emboss")) conv(EMBOSS);
	else if (!strcmp(o, "half")) { if (W > 1 && H > 1) half(); }
	else if (!strcmp(o, "invert")) for (i = 0; i < n; i++) px[i] = ~px[i];
	else if (!strcmp(o, "flip")) { for (i = 0; i < n; i++) if (i % W < W / 2) { u8 *q = px + i / W * W + W - 1 - i % W; t = px[i]; px[i] = *q; *q = t; } }
	else if (!strcmp(o, "equalize")) {
		u32 c = 0; histogram(h);
		for (i = 0; i < 256; i++) c += h[i], h[i] = c * 255 / n;
		for (i = 0; i < n; i++) px[i] = h[px[i]];
	}
	else if (!strcmp(o, "threshold")) {
		int used = v[1] && v[1][0] >= '0' && v[1][0] <= '9';
		if (used) t = num(v[1], NULL); else histogram(h), t = otsu(h);
		for (i = 0; i < n; i++) px[i] = px[i] > t ? 255 : 0;
		return used;
	}
	else return -1;
	return 0;
}
/* two pixels per character cell, 24 grays */
static void show(void)
{
	u32 x, y; int f, b, pf_ = -1, pb = -1;
	while (W > 80) half();
	for (y = 0; y + 1 < H; y += 2) {
		for (x = 0; x < W; x++) {
			f = 232 + px[y * W + x] * 24 / 256; b = 232 + px[(y + 1) * W + x] * 24 / 256;
			if (f != pf_ || b != pb) pf("\033[4;48;5;%u;38;5;%um", f, b), pf_ = f, pb = b;
			ps("\342\226\204");	/* the lower half: the upper one leaves stripes in the terminal of macOS, and the line under it closes the last gap */
		}
		ps("\033[0m\n"); pf_ = pb = -1;
	}
}
static int fd_, ch_;
static int byte(void) { u8 c; return ch_ = sys(NR_read, fd_, &c, 1) == 1 ? c : -1; }
static u32 pnum(void)
{
	u32 v = 0;
	while (ch_ >= 0 && (ch_ <= ' ' || ch_ == '#')) { if (ch_ == '#') while (byte() >= 0 && ch_ != '\n') ; byte(); }
	while (ch_ >= '0' && ch_ <= '9') v = v * 10 + ch_ - '0', byte();
	return v;
}
/* Reads a PGM file, or standard input for "-". Returns the pixels, NULL after an error message. */
static u8 *readpgm(const char *f)
{
	u32 n = 0, max; int k; long r;
	fd_ = f[0] == '-' && !f[1] ? 0 : sys(NR_open, f, 0, 0);
	if (fd_ < 0) return fail(f, fd_), NULL;
	if (byte() != 'P' || (byte() != '5' && ch_ != '2')) return fail("only PGM (P5/P2)", 22), NULL;
	k = ch_; byte(); W = pnum(); H = pnum(); max = pnum();
	if (!W || !H || W > MAXW || H > 1024 || !max || max > 255) return fail("size (max width 320)", 22), NULL;
	if (!(px = grab(W * H))) return fail("image", 12), NULL;
	if (k == '5') while (n < W * H && (r = sys(NR_read, fd_, px + n, W * H - n)) > 0) n += r;
	else for (; n < W * H && ch_ >= 0; n++) px[n] = pnum();
	return px;
}
static u32 since(struct ts *t0)
{ struct ts t1; sys(NR_clock_gettime, 1, &t1); return (u32)(t1.s - t0->s) * 1000000 + ((int)t1.ns - (int)t0->ns) / 1000; }
int img_main(int c, char **v)
{
	int i, k; u32 n = 0, a[2]; long r = 0; struct ts t0;
	if (c < 2) {
		ps("usage: img FILE.pgm [FILTER..] [> OUT.pgm]\n"
		   "filters: blur sharpen edges median emboss equalize threshold [N] invert flip half\n"
		   "try:     img /etc/moon.pgm\n         img /etc/moon.pgm blur edges\n");
		return 1;
	}
	if (!readpgm(v[1])) return 1;
	if (v[1][0] == '-') img_raw = 1;	/* picture in, picture out */
	sys(NR_clock_gettime, 1, &t0);
	for (i = 2; i < c; i += k + 1) if ((k = apply(v + i)) < 0) return fail(v[i], 22);
	n = since(&t0);
	if (!img_raw && term(1, NULL)) {
		a[0] = W; a[1] = H;
		show(); pf("%ux%u", a[0], a[1]);
		if (c > 2) pf(", filters: %u.%03u ms", n / 1000, n % 1000);
		pc('\n'); return 0;
	}
	pf("P5\n# %u us\n%u %u\n255\n", n, W, H); flush();
	for (n = 0; n < W * H && (r = sys(NR_write, 1, px + n, W * H - n)) > 0; ) n += r;
	return r < 0 ? fail("img", r) : 0;
}
#include "digit.c"
/* rx FILE SIZE: raw binary from the terminal (see mac/send.py) */
int rx_main(int c, char **v)
{
	struct { u32 i, o, c, l; u8 cc[20]; } old, t; u32 n, got = 0; long r = 0; int fd;
	if (c != 3) return fail("rx FILE SIZE", 22);
	n = num(v[2], NULL);
	if ((fd = sys(NR_open, v[1], 01101, 0644)) < 0) return fail(v[1], fd);
	sys(NR_ioctl, 0, 0x5401, &old); t = old; t.i = 0; t.l = 0; t.cc[1 + 5] = 0; t.cc[1 + 6] = 1;
	t.cc[1 + 5] = 50;	/* VTIME: give up after 5 s of silence */
	t.cc[1 + 6] = 0;
	sys(NR_ioctl, 0, 0x5402, &t);
	ps("ready\n"); flush();
	while (got < n && (r = sys(NR_read, 0, scratch, n - got > 512 ? 512 : n - got)) > 0) {
		if ((r = sys(NR_write, fd, scratch, r)) < 0) break;
		got += r;
	}
	sys(NR_ioctl, 0, 0x5404, &old);
	if (r < 0) return fail("rx", r);
	pf("%u of %u bytes\n", got, n);
	return got != n;
}
