/* view: PNG and JPEG pictures (and PGM, PPM) in the terminal, two points in every character.
 *	view [-w COLUMNS] [-t LINES] [FILE | -]
 * A picture never stands in memory as a whole: every row is added to the few points that the terminal can show.
 * JPEG is only calculated as fine as it is needed: 1, 2, 4 or 8 points for each block of 8. */
#define OWN_BYTE
#define BLANK 255			/* what is behind a transparent picture: white, as in a browser */
static char *more_(u32 n) { long r = sys(NR_mmap2, 0, n, 3, 0x22, -1, 0); return BADPTR(r) ? NULL : (char *)r; }
#define more more_
struct z;
static int byte_(struct z *z);
#define byte byte_
#include "../unpack.c"
#undef more

/* ---- reading ---- */
static u8 *ibuf; static u32 iat, igot; static int ifd, iend;
static int rb(void)			/* the next byte; 0 after the end, and iend says so */
{
	if (iat == igot) {
		long r = iend ? 0 : sys(NR_read, ifd, ibuf, 4096);
		if (r <= 0) { iend = 1; return 0; }
		igot = r; iat = 0;
	}
	return ibuf[iat++];
}
static u32 r16(void) { u32 a = rb(); return a << 8 | rb(); }
static u32 r32(void) { u32 a = r16(); return a << 16 | r16(); }
static void pass(u32 n) { while (n-- && !iend) rb(); }

/* ---- showing: rows of a w x h picture come in, tw x th points go out ---- */
static u32 w, h, tw, th, maxw, maxh, sy, ty, *sum, *xs; static u8 *upper; static int deep_, held;
static u32 cube(u32 v) { return v < 48 ? 0 : v < 115 ? 1 : (v - 35) / 40; }
static u32 dist(const u8 *c, u32 r, u32 g, u32 b) { int x = c[0] - (int)r, y = c[1] - (int)g, z = c[2] - (int)b; return 2 * x * x + 4 * y * y + 3 * z * z; }
static void colour_(int back, const u8 *c)
{
	if (deep_) { pf("\033[%d8;2;%u;%u;%um", 3 + back, c[0], c[1], c[2]); return; }
	{
		u32 r = cube(c[0]), g = cube(c[1]), b = cube(c[2]), k = (c[0] * 2 + c[1] * 5 + c[2]) / 8, n; u32 a = 16 + 36 * r + 6 * g + b;
		n = k < 4 ? 0 : k > 238 ? 23 : (k - 3) / 10; if (n > 23) n = 23;	/* one of the greys may be closer */
		if (dist(c, 8 + 10 * n, 8 + 10 * n, 8 + 10 * n) < dist(c, r ? 55 + 40 * r : 0, g ? 55 + 40 * g : 0, b ? 55 + 40 * b : 0)) a = 232 + n;
		pf("\033[%d8;5;%um", 3 + back, a);
	}
}
static void chars_(const u8 *a, const u8 *b)	/* a line of the terminal: points a above, b below */
{
	u32 i; const u8 *la = NULL, *lb = NULL;
	for (i = 0; i < tw; i++, a += 3, b += b ? 3 : 0) {
		if (!la || memcmp(a, la, 3)) colour_(0, a);
		if (b && (!lb || memcmp(b, lb, 3))) colour_(1, b);
		ps("\xe2\x96\x80"); la = a; lb = b;
	}
	ps("\033[0m\033[K\r\n"); flush();
}
static int size(u32 w_, u32 h_, u32 rw, u32 rh)	/* finds tw and th for rows of w_ points, of a picture that is rw x rh; 0: right */
{
	w = w_; h = h_; if (!w || !h || rw > 20000 || rh > 20000) return 1;
	tw = rw; th = rh;
	if (tw > maxw) th = (th * maxw + tw / 2) / tw, tw = maxw;
	if (th > maxh) tw = (rw * maxh + rh / 2) / rh, th = maxh;
	if (tw > w) th = (rh * w + rw / 2) / rw, tw = w;	/* never larger than what there is */
	if (th > h) th = h;
	if (!tw) tw = 1;
	if (!th) th = 1;
	sum = (u32 *)more_(tw * 20 + 8); if (!sum) return 1;
	xs = sum + 3 * tw; upper = (u8 *)(xs + tw); sy = ty = held = 0; return 0;
}
static void given(const u8 *r)	/* one row: w points of three bytes */
{
	u32 x, k, t, a = 0;
	if (ty >= th) return;
	for (x = 0; x < w; x++, r += 3) { sum[3 * a] += r[0]; sum[3 * a + 1] += r[1]; sum[3 * a + 2] += r[2]; xs[a]++; if ((x + 1) * tw / w > a && a + 1 < tw) a++; }
	sy++; t = sy * th / h; if (t == ty && sy < h) return;
	{ u8 *o = held ? (u8 *)sum : upper; for (x = 0; x < tw; x++) { u32 n = xs[x] ? xs[x] : 1, v[3]; for (k = 0; k < 3; k++) v[k] = sum[3 * x + k] / n; for (k = 0; k < 3; k++) o[3 * x + k] = v[k]; } if (held) chars_(upper, o); held = !held; }
	memset(sum, 0, tw * 16); ty = t;
}
static void done_(void) { if (held) chars_(upper, NULL); }

/* ---- PNG ---- */
struct png { u32 left, line, n; u8 depth, kind, lace, *row, *last, *rgb, pal[768], alpha[256]; };
static struct png *G;
static int byte_(struct z *z)		/* the packed data, which lies in many pieces */
{
	(void)z;
	while (!G->left) { u32 k; if (iend) return -1; pass(4); G->left = r32(); k = r32(); if (iend || k != 0x49444154) return iend = 1, -1; }
	G->left--; return rb();
}
static void unfilter(u8 *r, const u8 *u, u32 n, u32 bpp, int f)
{
	u32 i;
	for (i = 0; i < n; i++) {
		int a = i < bpp ? 0 : r[i - bpp], b = u[i], c = i < bpp ? 0 : u[i - bpp];
		if (f == 1) r[i] += a; else if (f == 2) r[i] += b; else if (f == 3) r[i] += (a + b) / 2;
		else if (f == 4) { int p = a + b - c, x = p < a ? a - p : p - a, y = p < b ? b - p : p - b, q = p < c ? c - p : p - c; r[i] += x <= y && x <= q ? a : y <= q ? b : c; }
	}
}
static void png_row(void)
{
	u32 x, k, v, al; const u8 *s = G->row + 1; u8 *o = G->rgb; int d = G->depth, st = d == 16 ? 2 : 1;
	for (x = 0; x < w; x++, o += 3) {
		al = 255;
		if (d < 8) { v = s[x * d / 8] >> (8 - d - x * d % 8) & ((1 << d) - 1); if (G->kind == 0) v = v * 255 / ((1 << d) - 1); }
		else v = 0;
		if (G->kind == 3) { if (d == 8) v = s[x]; memcpy(o, G->pal + 3 * v, 3); al = G->alpha[v]; }
		else if (G->kind & 2) { o[0] = s[0]; o[1] = s[st]; o[2] = s[2 * st]; s += 3 * st; if (G->kind & 4) al = *s, s += st; }
		else { if (d >= 8) v = *s, s += st; o[0] = o[1] = o[2] = v; if (G->kind & 4) al = *s, s += st; }
		if (al < 255) for (k = 0; k < 3; k++) o[k] = (o[k] * al + BLANK * (255 - al)) / 255;
	}
	given(G->rgb);
}
/* An interlaced picture comes in seven parts. The last one has every second row in full: that is enough here. */
static u32 skip_;
static int png_data(struct z *z, const u8 *p, u32 n)
{
	u32 bpp = G->line > 1 ? 0 : 0; static const u8 of[] = { 1, 0, 3, 1, 2, 0, 4 }; bpp = (of[G->kind] * G->depth + 7) / 8; (void)z;
	if (skip_) { u32 k = skip_ < n ? skip_ : n; skip_ -= k; p += k; n -= k; }
	while (n && ty < th) {
		u32 k = G->line - G->n; if (k > n) k = n; memcpy(G->row + G->n, p, k); G->n += k; p += k; n -= k;
		if (G->n == G->line) { u8 *t; unfilter(G->row + 1, G->last + 1, G->line - 1, bpp, G->row[0]); png_row(); t = G->row; G->row = G->last; G->last = t; G->n = 0; }
	}
	return ty >= th;		/* enough has been seen */
}
static const char *png(void)
{
	u32 n, k, i, a, b; struct z *z; static const u8 of[] = { 1, 0, 3, 1, 2, 0, 4 }; int bits;
	G = (struct png *)more_(sizeof *G); if (!G) return "not enough memory"; memset(G->alpha, 255, 256);
	pass(8 - 2); if (r32() != 13 || r32() != 0x49484452) return "damaged";
	a = r32(); b = r32(); G->depth = rb(); G->kind = rb(); rb(); rb(); G->lace = rb(); pass(4);
	if (iend || G->kind > 6 || !of[G->kind] || !G->depth || G->depth > 16 || (G->depth & (G->depth - 1)) || (G->depth < 8 && G->kind && G->kind != 3)) return "damaged";
	bits = of[G->kind] * G->depth;
	if (G->lace) {
		static const u8 x0[] = { 0, 4, 0, 2, 0, 1 }, y0[] = { 0, 0, 4, 0, 2, 0 }, dx[] = { 8, 8, 4, 4, 2, 2 }, dy[] = { 8, 8, 8, 4, 4, 2 };
		if (b < 2) return "too small";
		for (i = 0; i < 6; i++) { u32 pw = (a - x0[i] + dx[i] - 1) / dx[i], ph = (b - y0[i] + dy[i] - 1) / dy[i]; if (a > x0[i] && b > y0[i]) skip_ += ph * ((pw * bits + 7) / 8 + 1); }
	}
	if (a > 20000 || b > 20000) return "too large";
	if (size(a, b, a, b)) return "not enough memory"; if (G->lace) h = b / 2;
	for (;;) {
		n = r32(); k = r32(); if (iend) return "damaged";
		if (k == 0x504c5445 && n <= 768) { for (i = 0; i < n; i++) G->pal[i] = rb(); pass(4); }
		else if (k == 0x74524e53 && G->kind == 3 && n <= 256) { for (i = 0; i < n; i++) G->alpha[i] = rb(); pass(4); }
		else if (k == 0x49444154) { G->left = n; break; } else pass(n + 4);
	}
	G->line = (a * bits + 7) / 8 + 1; if (G->line > 32768) return "too wide";
	G->row = (u8 *)more_(G->line); G->last = (u8 *)more_(G->line); G->rgb = (u8 *)more_(3 * a); if (!G->row || !G->last || !G->rgb || !(z = zopen())) return "not enough memory";
	z->sink = png_data; byte_(z); byte_(z); if (blocks(z) && ty < th && sy < h) { done_(); return "damaged, or not complete"; }
	done_(); return NULL;
}

/* ---- JPEG ---- */
struct huff { u8 n[17], v[256]; int low[17], high[17], first[17]; };
struct comp { u8 id, hs, vs, q, dc, ac; int pred; u32 by; u8 *px; };
static struct jpeg { u16 q[4][64]; struct huff h[2][2]; struct comp c[3]; int nc, hm, vm, n, prog, al, every; short cos_[8][8]; u32 bits, have, stop; } *J;
static const u8 zig[] = { 0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };
static void fill_(void)
{
	while (J->have <= 24) {
		int c = 0; if (!J->stop) { c = rb(); if (c == 0xff) { int d = rb(); while (d == 0xff) d = rb(); if (d) J->stop = d, c = 0; } }
		J->bits |= (u32)c << (24 - J->have); J->have += 8;
	}
}
static u32 nbits(u32 n) { u32 v; if (!n) return 0; if (J->have < n) fill_(); v = J->bits >> (32 - n); J->bits <<= n; J->have -= n; return v; }
static int sym_(struct huff *f)
{
	int l, c; if (J->have < 16) fill_();
	for (l = 1; l < 17; l++) { c = J->bits >> (32 - l); if (f->n[l] && c <= f->high[l]) { J->bits <<= l; J->have -= l; return f->v[(f->first[l] + c - f->low[l]) & 255]; } }
	J->bits <<= 16; J->have -= 16; return 0;
}
static int extend(int v, int n) { return n && v < 1 << (n - 1) ? v - (1 << n) + 1 : v; }
/* The block as n x n points: the lowest n frequencies are the picture made n/8 as large. */
static void block_(struct comp *c, u8 *out)
{
	int f[64], t[64], n = J->n, k, i, u, x, y; const u16 *q = J->q[c->q];
	memset(f, 0, sizeof f); k = sym_(&J->h[0][c->dc]) & 15; c->pred += extend(nbits(k), k); f[0] = c->pred * (1 << J->al) * q[0];
	if (!J->prog) for (i = 1; i < 64; i++) {
		int s = sym_(&J->h[1][c->ac]), r = s >> 4; s &= 15; if (!s) { if (r != 15) break; i += 15; continue; }
		i += r; if (i > 63) break; u = extend(nbits(s), s); k = zig[i]; if ((k & 7) < n && k >> 3 < n) f[k] = u * q[i];
	}
	if (n == 1) { k = (f[0] + 4) / 8 + 128; *out = k < 0 ? 0 : k > 255 ? 255 : k; return; }
	for (y = 0; y < n; y++) for (x = 0; x < n; x++) { int s = 0; for (u = 0; u < n; u++) s += f[y * 8 + u] * J->cos_[x][u]; t[y * 8 + x] = (s + 1024) >> 11; }
	for (x = 0; x < n; x++) for (y = 0; y < n; y++) { int s = 0; for (u = 0; u < n; u++) s += t[u * 8 + x] * J->cos_[y][u]; s = ((s + 16384) >> 15) + 128; out[y * c->by + x] = s < 0 ? 0 : s > 255 ? 255 : s; }
}
static int clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static const char *scan(void)
{
	u32 mx, my, nx, ny, x, y, out; int i, a, b, n, left; u8 *rgb; static const u16 cs[] = { 4096, 4017, 3784, 3406, 2896, 2276, 1567, 799 };	/* cosine of 0 to 7 sixteenths of pi, times 4096 */
	u32 W_ = J->hm * 8, H_ = J->vm * 8, rw = w, rh = h;
	/* as fine as the terminal can show it, and no finer */
	{ u32 t = w, k = h; if (t > maxw) k = k * maxw / t, t = maxw; if (k > maxh) t = t * maxh / k; for (n = 1; n < 8 && rw * n / 8 < t; n *= 2) ; } if (J->prog) n = 1; J->n = n;
	for (x = 0; x < (u32)n; x++) for (y = 0; y < (u32)n; y++) { int k = (2 * x + 1) * y * (8 / n) % 32, s = 1; if (k > 16) k = 32 - k; if (k > 8) k = 16 - k, s = -1; J->cos_[x][y] = k == 8 ? 0 : s * (y ? cs[k] : 2896); }
	nx = (rw + W_ - 1) / W_; ny = (rh + H_ - 1) / H_; out = (rw * n + 7) / 8;
	if (size(out, (rh * n + 7) / 8, rw, rh) || !(rgb = (u8 *)more_(3 * out))) return "not enough memory";
	for (i = 0; i < J->nc; i++) { struct comp *c = &J->c[i]; c->by = nx * c->hs * n; if (!(c->px = (u8 *)more_(c->by * c->vs * n))) return "not enough memory"; }
	left = J->every;
	for (my = 0; my < ny && ty < th; my++) {
		for (mx = 0; mx < nx; mx++) {
			if (J->every && !left) {	/* here the counting begins again */
				J->bits = J->have = 0; if (!J->stop) { int c; do { while (!iend && rb() != 0xff) ; while ((c = rb()) == 0xff) ; } while (!iend && !c); J->stop = c; }
				if (J->stop >= 0xd0 && J->stop <= 0xd7) J->stop = 0; for (i = 0; i < 3; i++) J->c[i].pred = 0; left = J->every;
			}
			left--;
			for (i = 0; i < J->nc; i++) { struct comp *c = &J->c[i]; for (b = 0; b < c->vs; b++) for (a = 0; a < c->hs; a++) block_(c, c->px + b * n * c->by + (mx * c->hs + a) * n); }
		}
		for (y = 0; y < (u32)J->vm * n && sy < h; y++) {
			u8 *o = rgb, *l = J->c[0].px + y * J->c[0].vs / J->vm * J->c[0].by, *p = l, *r = l; if (J->nc == 3) p = J->c[1].px + y * J->c[1].vs / J->vm * J->c[1].by, r = J->c[2].px + y * J->c[2].vs / J->vm * J->c[2].by;
			for (x = 0; x < out; x++, o += 3) {
				int Y = l[x * J->c[0].hs / J->hm], B, R; if (J->nc < 3) { o[0] = o[1] = o[2] = Y; continue; }
				B = p[x * J->c[1].hs / J->hm] - 128; R = r[x * J->c[2].hs / J->hm] - 128;
				o[0] = clip(Y + (359 * R >> 8)); o[1] = clip(Y - ((88 * B + 183 * R) >> 8)); o[2] = clip(Y + (454 * B >> 8));
			}
			given(rgb);
		}
		if (iend) { done_(); return "damaged, or not complete"; }
	}
	done_(); return NULL;
}
static const char *jpeg(void)		/* after ff d8 */
{
	int m, i, k; u32 n;
	J = (struct jpeg *)more_(sizeof *J); if (!J) return "not enough memory";
	for (;;) {
		while (!iend && rb() != 0xff) ; while ((m = rb()) == 0xff) ; if (iend) return "damaged"; if (!m || m == 1 || (m >= 0xd0 && m <= 0xd8)) continue; if (m == 0xd9) return "empty";
		n = r16(); if (n < 2) return "damaged"; n -= 2;
		if (m == 0xdb) while (n >= 65 && !iend) { int t = rb(); n--; for (i = 0; i < 64; i++) J->q[t & 3][i] = t >> 4 ? r16() : (u32)rb(); n -= t >> 4 ? 128 : 64; if (n > 65535) return "damaged"; }
		else if (m == 0xc4) while (n >= 17 && !iend) {
			int t = rb(), code = 0, at = 0; struct huff *f = &J->h[t >> 4 & 1][t & 1]; for (i = 1; i < 17; i++) f->n[i] = rb(); n -= 17;
			for (i = 1; i < 17; i++) { f->low[i] = code; f->first[i] = at; at += f->n[i]; code += f->n[i]; f->high[i] = code - 1; code <<= 1; } if (at > 256 || (u32)at > n) return "damaged"; for (i = 0; i < at; i++) f->v[i] = rb(); n -= at;
		}
		else if (m == 0xdd) J->every = r16(), n -= 2, pass(n), n = 0;
		else if (m == 0xc0 || m == 0xc1 || m == 0xc2) {
			J->prog = m == 0xc2; if (rb() != 8) return "of a kind that is not known here"; h = r16(); w = r16(); J->nc = rb(); if ((J->nc != 1 && J->nc != 3) || !w || !h) return "of a kind that is not known here"; J->hm = J->vm = 1;
			for (i = 0; i < J->nc; i++) { struct comp *c = &J->c[i]; c->id = rb(); k = rb(); c->hs = k >> 4; c->vs = k & 15; c->q = rb() & 3; if (!c->hs || c->hs > 4 || !c->vs || c->vs > 4) return "damaged"; if (c->hs > J->hm) J->hm = c->hs; if (c->vs > J->vm) J->vm = c->vs; }
			if (J->nc == 1) J->c[0].hs = J->c[0].vs = J->hm = J->vm = 1; pass(n - 6 - 3 * J->nc);
		}
		else if (m > 0xc4 && m < 0xd0 && m != 0xc8 && m != 0xcc) return "of a kind that is not known here";
		else if (m == 0xda) {
			int ns = rb(), ss, j; if (!J->hm) return "damaged";
			for (i = 0; i < ns; i++) { int id = rb(); k = rb(); for (j = 0; j < J->nc; j++) if (J->c[j].id == id) J->c[j].dc = k >> 4 & 1, J->c[j].ac = k & 1; }
			ss = rb(); rb(); k = rb(); J->al = J->prog ? k & 15 : 0; if (ns != J->nc || ss) return "of a kind that is not known here"; return scan();
		}
		else pass(n);
	}
}

/* ---- PGM, PPM ---- */
static u32 number_(void) { u32 v = 0, c; for (;;) { c = rb(); if (iend) return 0; if (c == '#') while (!iend && rb() != '\n') ; else if (c >= '0' && c <= '9') break; } do v = v * 10 + c - '0'; while ((c = rb()) >= '0' && c <= '9' && v < 100000); return v; }
static const char *pnm(int k)
{
	u32 a = number_(), b = number_(), x, y; u8 *r; number_(); if (!a || !b || size(a, b, a, b) || !(r = (u8 *)more_(3 * a))) return "damaged, or too large";
	for (y = 0; y < b; y++) { for (x = 0; x < a; x++) { r[3 * x] = rb(); r[3 * x + 1] = k == 6 ? rb() : r[3 * x]; r[3 * x + 2] = k == 6 ? rb() : r[3 * x]; } if (iend) break; given(r); }
	done_(); return iend && y < b ? "not complete" : NULL;
}
int view_main(int c, char **v)
{
	const char *val[2] = { NULL, NULL }, *e, *n; u32 a; u16 ws[4] = { 0 }; me = "view"; opts(&c, &v, "w:t:", val); if (c > 1 || (!c && term(0, NULL))) return usage();
	n = c ? v[0] : "-"; ifd = n[0] == '-' && !n[1] ? 0 : (int)sys(NR_open, n, 0, 0); if (ifd < 0) return fail(n, ifd); if (!(ibuf = (u8 *)more_(4096))) return bad("not enough memory");
	sys(NR_ioctl, 1, 0x5413, ws); maxw = val[0] ? num(val[0], NULL) : ws[1] ? ws[1] : 80; maxh = 2 * (val[1] ? num(val[1], NULL) : ws[0] > 2 ? (u32)ws[0] - 1 : 40); if (!maxw || maxw > 400) maxw = 80; if (!maxh || maxh > 800) maxh = 80;
	e = env("COLORTERM"); deep_ = e && (strstr(e, "true") || strstr(e, "24"));
	a = r16(); if (a == 0x8950) e = png(); else if (a == 0xffd8) e = jpeg(); else if (a == 0x5035 || a == 0x5036) e = pnm(a & 15);
	else e = a == 0x4749 ? "a GIF, which is not known here" : a == 0x5249 ? "a WebP, which is not known here" : iend ? "empty" : "no picture that is known here: PNG, JPEG, PGM, PPM";
	if (!e) return 0; flush(); ofd = 2; pf("view: %s: %s\r\n", n[0] == '-' ? "the picture" : n, e); flush(); return 1;
}
#undef byte
