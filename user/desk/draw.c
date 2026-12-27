/* The screen: cells are painted from the wallpaper up into a few rows at a time, compared with what the terminal shows,
 * and only the differences are sent. */
#include "desk.h"
int W, H, theme, wallpaper, rows0; u32 sent, now; struct box clip;
static cell *front, *band; static u32 room; static int by; static u8 *dx0, *dx1; static int deep;	/* deep: 1 256 colours, 2 all of them */
#define BAND 6
static u8 near_[256]; static u8 rgb[256][3];
/* the palette: RRGGBB and the colour of 256 that comes closest to what is meant */
struct tone { u32 rgb; u8 x; };
static const struct tone ansi[16] = { { 0x2b1a24, 235 }, { 0xf0476c, 204 }, { 0x3ddc84, 78 }, { 0xffb12b, 214 }, { 0x7aa7ff, 111 }, { 0xff6fb1, 212 }, { 0x5ed6d0, 80 }, { 0xe8d5df, 254 }, { 0x7d6272, 243 }, { 0xff7d9b, 211 }, { 0x7df0ae, 121 }, { 0xffd27a, 222 }, { 0xa8c5ff, 153 }, { 0xffa9d2, 218 }, { 0x9be9e4, 158 }, { 0xffffff, 231 } };
static const struct tone ansi_light[16] = { { 0x3a0d24, 235 }, { 0xc81e4a, 161 }, { 0x1c8a4c, 29 }, { 0xa86400, 130 }, { 0x2a5bd7, 26 }, { 0xb3124f, 125 }, { 0x0f7f86, 30 }, { 0x5d4452, 240 }, { 0x8f7886, 245 }, { 0xe0315f, 161 }, { 0x26a65f, 35 }, { 0xc67c08, 172 }, { 0x4a7bf0, 33 }, { 0xd6337a, 168 }, { 0x1ba0a8, 37 }, { 0x1c0a14, 232 } };
static const struct tone tones[2][24] = { {
	{ 0x1a0a13, 233 }, { 0xf6e3ec, 255 }, { 0x3d1d2f, 89 }, { 0xffeaf3, 255 }, { 0x2c1723, 236 }, { 0xa88a99, 246 }, { 0x1f1119, 234 }, { 0xf0dee7, 254 }, { 0xa08393, 246 }, { 0x2e1a26, 236 }, { 0x7a1f4a, 125 }, { 0xffffff, 231 },
	{ 0xff3d8b, 204 }, { 0xb3124f, 125 }, { 0x3ddc84, 78 }, { 0xffb12b, 214 }, { 0x7aa7ff, 111 }, { 0xffffff, 231 }, { 0x24101a, 234 }, { 0x3a2130, 237 }, { 0x6a5060, 241 }, { 0xffb3d1, 218 }, { 0x26141e, 235 }, { 0x8c7a86, 245 } }, {
	{ 0xfff4f8, 255 }, { 0x3a0d24, 235 }, { 0xf9d3e2, 224 }, { 0x4a1230, 53 }, { 0xf6eaf0, 255 }, { 0x9a8290, 245 }, { 0xffffff, 231 }, { 0x3a1a2a, 236 }, { 0x927a87, 244 }, { 0xf5edf1, 255 }, { 0xffc4dc, 218 }, { 0x4a0a2a, 53 },
	{ 0xe0246f, 162 }, { 0xb3124f, 125 }, { 0x1e9e58, 35 }, { 0xd98a00, 172 }, { 0x2f6be6, 27 }, { 0xffffff, 231 }, { 0x24101a, 234 }, { 0xf7d6e3, 224 }, { 0xc9b3be, 250 }, { 0xb3124f, 125 }, { 0xfaf0f4, 255 }, { 0x9a8a93, 246 } } };
static const struct tone walls[2][24] = { {	/* sky from the top down, hills from the back to the front; then the berry */
	{ 0x200917, 234 }, { 0x2e0b20, 235 }, { 0x480f2e, 53 }, { 0x6b153f, 89 }, { 0x941d50, 125 }, { 0xc8376e, 168 }, { 0x6a1340, 89 }, { 0x430c2b, 53 }, { 0x1f0814, 233 }, { 0xf65d9b, 205 }, { 0x3ddc84, 78 }, { 0x24945a, 29 },
	{ 0xff3d8b, 204 }, { 0xe02c74, 198 }, { 0xcc1c5e, 161 }, { 0xb3124f, 125 }, { 0x970f43, 125 }, { 0xffb3d1, 218 }, { 0x6e0a31, 89 }, { 0xffffff, 231 }, { 0x1c1c1c, 234 }, { 0x444444, 238 }, { 0x878787, 102 }, { 0xd0d0d0, 252 } }, {
	{ 0xfff3f7, 231 }, { 0xffe9f1, 255 }, { 0xffddea, 224 }, { 0xffcfe1, 224 }, { 0xffbdd7, 218 }, { 0xffa9cb, 218 }, { 0xfb92bb, 211 }, { 0xf078a8, 211 }, { 0xe05c94, 168 }, { 0xffffff, 231 }, { 0x3ddc84, 78 }, { 0x24945a, 35 },
	{ 0xff3d8b, 204 }, { 0xe02c74, 198 }, { 0xcc1c5e, 161 }, { 0xb3124f, 125 }, { 0x970f43, 125 }, { 0xffb3d1, 218 }, { 0x6e0a31, 89 }, { 0xffffff, 231 }, { 0x1c1c1c, 234 }, { 0x444444, 238 }, { 0x878787, 102 }, { 0xd0d0d0, 252 } } };
#include "icons.h"
static u32 xterm(int i) { static const u8 l[] = { 0, 95, 135, 175, 215, 255 }; if (i > 231) { u32 g = 8 + (i - 232) * 10; return g << 16 | g << 8 | g; } i -= 16; return l[i / 36] << 16 | l[i / 6 % 6] << 8 | l[i % 6]; }
static int nearest(u32 c)	/* of the 240 fixed colours; what has a colour does not turn grey */
{ u32 bd = ~0u; int i, best = 16, hi = c >> 16, lo = c >> 8 & 255; if (lo > hi) i = lo, lo = hi, hi = i; i = c & 255; if (i > hi) hi = i; if (i < lo) lo = i; hi -= lo; for (i = 16; i < 256; i++) { u32 x = xterm(i); if ((i == 52 || i == 88) && (c & 255) * 3 > c >> 16) continue;	/* plum turns to violet, not to brown */ if (hi > 44 && x >> 16 == (x & 255) && x >> 16 == (x >> 8 & 255)) continue; { int r = (int)(c >> 16) - (int)(x >> 16), g = (int)(c >> 8 & 255) - (int)(x >> 8 & 255), b = (int)(c & 255) - (int)(x & 255); u32 d = 3 * r * r + 5 * g * g + 2 * b * b; if (d < bd) bd = d, best = i; } } return best; }
static void tone(int i, u32 c, int x)
{
	u32 s; rgb[i][0] = c >> 16; rgb[i][1] = c >> 8; rgb[i][2] = c; near_[i] = x ? x : nearest(c); s = theme ? 200 : 118;	/* how much light the shadow leaves, of 256 */
	if (i >= SHADE) return; if (deep == 1) c = xterm(near_[i]); c = (c >> 16) * s >> 8 << 16 | (c >> 8 & 255) * s >> 8 << 8 | ((c & 255) * s >> 8); i += SHADE; rgb[i][0] = c >> 16; rgb[i][1] = c >> 8; rgb[i][2] = c; near_[i] = nearest(c);
}
static void palette(void)
{
	int i; static const u8 l[] = { 0, 95, 175, 255 }; const struct tone *a = theme ? ansi_light : ansi;
	for (i = 0; i < 16; i++) tone(i, a[i].rgb, a[i].x); for (i = 0; i < 24; i++) tone(BAR + i, tones[theme][i].rgb, tones[theme][i].x), tone(WALL + i, walls[theme][i].rgb, walls[theme][i].x);
	for (i = 0; i < 64; i++) tone(CUBE + i, l[i >> 4] << 16 | l[i >> 2 & 3] << 8 | l[i & 3], 0); for (i = 0; i < TONES; i++) tone(CUBE + SHADE + i, icon_tones[i].rgb, icon_tones[i].x);	/* icons stand in no shadow, and pictures use other colours of the cube there */
}
void *get(u32 n) { long p = sys(NR_mmap2, 0, n, 3, 0x22, -1, 0); return BADPTR(p) ? NULL : (void *)p; } void giveback(void *p, u32 n) { if (p) sys(NR_munmap, p, n); }
/* ---- to the terminal ---- */
static char out[1024]; static u32 nout; static int px, py, pf_, pb_, pa_;	/* where the terminal is and how it writes */
static void send(void) { u32 i = 0; long r; while (i < nout && (r = sys(NR_write, 1, out + i, nout - i)) > 0) i += r; sent += nout; nout = 0; }
static void oc(int c) { if (nout == sizeof out) send(); out[nout++] = c; } void os(const char *s) { while (*s) oc(*s++); }
static void on(u32 v) { char b[12], *p = b + 11; *p = 0; do *--p = '0' + v % 10; while (v /= 10); os(p); }
static void colour(int c, int bg) { oc(bg ? '4' : '3'); os("8;"); if (deep == 2) { os("2;"); on(rgb[c][0]); oc(';'); on(rgb[c][1]); oc(';'); on(rgb[c][2]); } else os("5;"), on(near_[c]); }
static int same(int a, int b) { return a == b || (a >= 0 && b >= 0 && deep == 1 && near_[a] == near_[b]); }
static void emit(int x, int y, cell c)
{
	u32 ch = CHAR(c.ch); int a = c.ch >> 14, first = 1;
	if (y != py || x != px) { os("\033["); if (y == py && x > px) { if (x - px > 1) on(x - px); oc('C'); } else { on(y + 1); if (x) oc(';'), on(x + 1); oc('H'); } }
	if (a != pa_ || (ch != ' ' && !same(c.fg, pf_)) || !same(c.bg, pb_)) {
		os("\033["); if (a != pa_) { if (pa_ & ~a) oc('0'), first = 0, pf_ = pb_ = -1, pa_ = 0; if (a & ~pa_ & 1) { if (!first) oc(';'); oc('1'); first = 0; } if (a & ~pa_ & 2) { if (!first) oc(';'); oc('4'); first = 0; } pa_ = a; }
		if (ch != ' ' && !same(c.fg, pf_)) { if (!first) oc(';'); colour(pf_ = c.fg, 0); first = 0; } if (!same(c.bg, pb_)) { if (!first) oc(';'); colour(pb_ = c.bg, 1); } oc('m'); }
	if (ch < 128) oc(ch); else if (ch < 2048) oc(192 | ch >> 6), oc(128 | (ch & 63)); else oc(224 | ch >> 12), oc(128 | (ch >> 6 & 63)), oc(128 | (ch & 63));
	px = x + 1; py = y; if (px >= W) px = -1;
}
/* ---- painting ---- */
static cell *at(int x, int y) { if (x < clip.x || y < clip.y || x >= clip.x + clip.w || y >= clip.y + clip.h || y < by || y >= by + BAND) return NULL; return band + (y - by) * W + x; }
static int behind(cell *c, int lower) { return CHAR(c->ch) == HALF && !lower ? c->fg : c->bg; }
void put(int x, int y, u32 ch, int fg, int bg) { cell *c = at(x, y); if (!c) return; if (bg < 0) bg = c->bg; c->ch = ch; c->fg = fg; c->bg = bg; }
u32 plain(u32 c)	/* what surely takes one column in every terminal; anything else becomes a box */
{ static const u16 ok[] = { 0x20, 0x7e, 0xa0, 0xac, 0xae, 0x2ff, 0x370, 0x482, 0x48a, 0x58f, 0x1e00, 0x1fff, 0x2010, 0x2027, 0x2030, 0x205e, 0x2070, 0x2319, 0x231c, 0x2328, 0x232b, 0x23e8, 0x2400, 0x25fc, 0x2710, 0x2727, 0x2729, 0x274b, 0x2758, 0x2794, 0x27c0, 0x2b1a }; u32 i; for (i = 0; i < sizeof ok / 2; i += 2) if (c >= ok[i] && c <= ok[i + 1]) return c; return 0x25a1; }
static u32 utf(const char **s) { const u8 *p = (const u8 *)*s; u32 c = *p++; int n = c < 0xc0 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3; if (n) c &= 63 >> n; while (n-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 63); *s = (const char *)p; return c < 0x7f ? c : plain(c); }
int text(int x, int y, const char *s, int fg, int bg, int max) { int n = 0, a = fg >> 8 & 3; if (y < by || y >= by + BAND) { while (*s && n < max) utf(&s), n++; return n; } while (*s && n < max) { u32 c = utf(&s); if (c < 32) c = '?'; put(x + n++, y, c | a << 14, fg & 255, bg); } return n; }
void fill(int x, int y, int w, int h, int bg) { int i, j; for (j = y < by ? by : y; j < y + h && j < by + BAND; j++) for (i = x; i < x + w; i++) put(i, j, ' ', TEXT, bg); }
void dot(int x, int y2, int col) { cell *c = at(x, y2 >> 1); int up, lo; if (!c) return; up = behind(c, 0); lo = behind(c, 1); if (y2 & 1) lo = col; else up = col; if (up == lo) c->ch = ' ', c->fg = up; else c->ch = HALF, c->fg = up; c->bg = lo; }
static int dark(int c) { return c < CUBE ? c + SHADE : c < SHADE ? CUBE + ((c - CUBE) >> 1 & 0x15) : c; }	/* of the cube: the level that is half as light */
void shadow(int x, int y, int w, int h)	/* below and to the right of a window */
{
	int i; cell *c; for (i = y + 1; i < y + h; i++) { if ((c = at(x + w, i))) c->fg = dark(c->fg), c->bg = dark(c->bg); if ((c = at(x + w + 1, i))) c->fg = dark(c->fg), c->bg = dark(c->bg); }
	for (i = x + 2; i < x + w + 2; i++) if ((c = at(i, y + h))) { int u = CHAR(c->ch); if (u == ' ' || u == HALF) { int up = behind(c, 0), lo = behind(c, 1); c->ch = HALF; c->fg = dark(up); c->bg = lo; } else c->fg = dark(c->fg), c->bg = dark(c->bg); }
}
static void corner(int x, int y, u32 ch, int lower, int col) { cell *c = at(x, y); if (!c) return; { int b = behind(c, lower); c->ch = ch; c->fg = col; c->bg = b; } }
void rounded(int x, int y, int w, int h, int top, int bottom)	/* a plate without its four corners */
{ corner(x, y, 0x259f, 0, top); corner(x + w - 1, y, 0x2599, 0, top); fill(x + 1, y, w - 2, 1, top); if (h > 2) fill(x, y + 1, w, h - 2, bottom); if (h > 1) { corner(x, y + h - 1, 0x259c, 1, bottom); corner(x + w - 1, y + h - 1, 0x259b, 1, bottom); fill(x + 1, y + h - 1, w - 2, 1, bottom); } }
void icon(int x, int y, int a, int small)
{ int i, w = small ? 4 : 8; const u8 *q = small ? icon_small[a][0] : icon_big[a][0]; for (i = 0; i < (small ? 8 : 32); i++, q += 3) { cell *c = at(x + i % w, y + i / w); if (!c) continue; if (q[0] == 63) { if (q[2] < 255) c->ch = ' ', c->bg = q[2]; } else c->bg = q[2] < 255 ? q[2] : behind(c, 1), c->fg = q[1] < 255 ? q[1] : c->bg, c->ch = 0x2580 + q[0]; } }
void button(int x, int y, const char *s, int on_) { int n = strlen(s), bg = on_ ? ACCENT : FIELD, fg = on_ ? WHITE : TEXT; put(x, y, ' ', fg, bg); n = text(x + 1, y, s, fg | (on_ ? B : 0), bg, 40); put(x + 1 + n, y, ' ', fg, bg); }
void dirty(int x, int y, int w, int h) { int i, x1 = x + w; if (x < 0) x = 0; if (x1 > W) x1 = W; if (x >= x1) return; if (h > H) h = H; for (i = y < 0 ? 0 : y; i < y + h && i < H; i++) { if (x < dx0[i]) dx0[i] = x; if (x1 > dx1[i]) dx1[i] = x1; } }
void all(void) { dirty(0, 0, W, H); }
void wall(void), layers(void);
void paint(void)	/* everything that is dirty */
{
	int i, x, y, any = 0; for (by = 0; by < H; by += BAND) {
		int x0 = W, x1 = 0, y0 = H, y1 = 0; for (i = by; i < by + BAND && i < H; i++) if (dx1[i]) { if (dx0[i] < x0) x0 = dx0[i]; if (dx1[i] > x1) x1 = dx1[i]; if (i < y0) y0 = i; y1 = i; }
		if (x1 <= x0) continue; clip.x = x0; clip.w = x1 - x0; clip.y = y0; clip.h = y1 - y0 + 1; layers(); if (!any++) os("\033[?2026h\033[?25l");
		for (y = y0; y <= y1; y++) { if (!dx1[y]) continue; for (x = dx0[y]; x < dx1[y]; x++) { cell c = band[(y - by) * W + x], *f_ = front + y * W + x; if (CHAR(c.ch) == HALF && same(c.fg, c.bg)) c.ch = ' '; if (CHAR(c.ch) == ' ' && !(c.ch & LINE)) c.ch = ' ', c.fg = f_->fg; if (c.ch == f_->ch && (c.ch == ' ' || c.fg == f_->fg) && c.bg == f_->bg) continue;
			*f_ = c; if (c.ch == ' ') { int m = 1; while (x + m < dx1[y]) { cell *q = band + (y - by) * W + x + m; if (!(CHAR(q->ch) == ' ' && !(q->ch & LINE)) && !(CHAR(q->ch) == HALF && same(q->fg, q->bg))) break; if (!same(q->bg, c.bg)) break; m++; }	/* a long empty run: let the terminal erase it in this colour */
				if (m > 8) { emit(x, y, c); os("\033["); on(m - 1); oc('X'); while (--m) { x++; f_[1].ch = ' '; f_[1].bg = c.bg; f_++; } continue; } } emit(x, y, c); } dx0[y] = 255; dx1[y] = 0; } }
	if (any) { if (curx >= 0) { os("\033["); on(cury + 1); oc(';'); on(curx + 1); os("H\033[?25h"); px = curx; py = cury; } os("\033[?2026l"); } send();
}
int screen(void)	/* the size of the terminal; 1: it is another one now */
{
	u16 ws[4] = { 0 }; int w, h; u32 n; sys(NR_ioctl, 1, 0x5413, ws); w = ws[1] ? ws[1] : 80; h = ws[0] ? ws[0] : 24; if (w > 200) w = 200; if (h > 66) h = 66; if (w < 40) w = 40; if (h < 12) h = 12; if (w == W && h == H) return 0;
	giveback(front, room); W = w; H = h; n = W * H * 4 + W * BAND * 4 + 2 * H; room = n = (n + 4095) & ~4095u; if (!(front = get(n))) return -1; band = front + W * H; dx0 = (u8 *)(band + W * BAND); dx1 = dx0 + H; return 1;
}
void forget(void) { u32 i; for (i = 0; i < (u32)(W * H); i++) front[i].ch = 0; for (i = 0; i < (u32)H; i++) dx0[i] = 0, dx1[i] = W; px = py = pf_ = pb_ = -1; pa_ = 0; }	/* the terminal may show anything */
void set_theme(int t) { const char *c = env("COLORTERM"); theme = t; deep = c && (!strcmp(c, "truecolor") || !strcmp(c, "24bit")) ? 2 : 1; palette(); if (front) forget(); }
void restore(void) { os("\033[0m\033[?1006l\033[?1002l\033[?2004l\033[?25h\033[?1049l"); send(); }
void begin(void) { os("\033[?1049h\033[?1002h\033[?1006h\033[?2004h\033[0m\033[2J"); }
/* ---- the wallpaper: flat shapes, so that a whole screen costs few bytes ---- */
static int sine(int a)	/* a: 1024 is once around; -256..256 */
{ static const u16 q[] = { 0, 50, 98, 142, 181, 213, 237, 251, 256 }; int s = 1, i; a &= 1023; if (a >= 512) a -= 512, s = -1; if (a > 256) a = 512 - a; i = a >> 5; return s * (i == 8 ? 256 : q[i] + ((q[i + 1] - q[i]) * (a & 31) >> 5)); }
static const short drops[] = { 946, 667, 548, 817, 661, 1070, 900, 1070, 972, 962, 614, 667, 1013, 817, 596, 967, 781, 1136, 781, 660, 680, 830, 881, 830, 781, 1001 };	/* our logo, 0..1300 */
int faces;	/* there is room for them */
int berry(int x, int y)	/* the colour of the logo at a point, or -1 */
{
	int i, dx, dy, d; for (i = 24; i >= 0; i -= 2) { dx = x - drops[i]; dy = y - drops[i + 1]; d = dx * dx + dy * dy; if (d > 112 * 112) continue; if (d > 90 * 90) return BERRY + 4;
		if (faces) { int ex = dx - (drops[i] - 781) / 6, ey = dy - (drops[i + 1] - 830) / 9; if ((ey > 4 && ey < 28 && ((ex > -48 && ex < -22) || (ex > 22 && ex < 48))) || (ey > 42 && ey < 62 && ex > -20 && ex < 20)) return BERRY + 6; }
		dx += 40; dy += 44; if (dx * dx + dy * dy < 30 * 30) return BERRY + 5; return BERRY + (i < 18 ? i & 4 ? 2 : 1 : 0); }
	if (y > 640 && y < 1140 && x > 600 && x < 960 && (x - 781) * (x - 781) + (y - 860) * (y - 860) < 240 * 240) return BERRY + 4;
	/* two leaves and the stem: lenses between two circles */
	dx = x - 640; dy = y - 360; if (dx * dx + (dy - 150) * (dy - 150) < 230 * 230 && (dx - 60) * (dx - 60) + (dy + 60) * (dy + 60) < 190 * 190 && x < 790) return dx - dy > 40 ? WALL + 10 : WALL + 11;
	dx = x - 905; if (dx * dx + (dy - 170) * (dy - 170) < 210 * 210 && (dx + 40) * (dx + 40) + (dy + 30) * (dy + 30) < 170 * 170 && x >= 780) return WALL + 10;
	return -1;
}
#include "raspberry.h"
static int size;	/* how high it was drawn the last time */
int raspberry(int x, int y, int w, int h)	/* its colour at a point, seen from the middle of a place of w by h, as large as there is room; 0 beside it, and in a place that is too small */
{
	static const u8 c[] = { 0, BERRY + 5, BERRY, BERRY + 2, BERRY + 4, BERRY + 6, WALL + 10, WALL + 11 }; int z = h >= 82 && w >= 100 ? 2 : 1, big = h >= 60 * z + 2 && w >= 72 * z + 4, ph = big ? 60 : 40, pw = big ? 72 : 48; u32 k; const u8 *p = big ? rasp60 : rasp40;
	if (h < 40 || w < 52) { size = h * 3 / 4; return 0; } size = ph * z; x += pw * z / 2; y += ph * z / 2; if (x < 0 || y < 0 || (x /= z) >= pw || (y /= z) >= ph) return 0; k = 3 * (y * pw + x); return c[(p[k >> 3] | p[(k >> 3) + 1] << 8) >> (k & 7) & 7];
}
static int fruit(int x, int y)	/* it stands before a faint disc, between the bar and the dock */
{ int h = 2 * (H - 1 - dock_h()), c; x -= W / 2; y -= 2 + h / 2; if ((c = raspberry(x, y, W, h))) return c; h = size * 5 / 8; return WALL + (x * x + y * y < h * h); }
static int behind_all(int x, int y, int pw, int ph)	/* one half cell of the wallpaper */
{
	int c, u, v, k = ph, h0, h1, h2; if (!wallpaper) return fruit(x, y); if (wallpaper == 3) return WALL + 1;
	{ int size = ph * 5 / 8; faces = size > 43; int cx = pw * 73 / 100, cy = ph * 41 / 100; u = (x - cx) * 1000 / size + 781; v = (y - cy) * 1000 / size + 780; if (wallpaper == 1 && u > 380 && u < 1180 && v > 200 && v < 1260 && (c = berry(u, v)) >= 0) return c; }
	h0 = k * 62 / 100 + (sine(x * 700 / pw + 300) * k / 1900) + (sine(x * 1500 / pw) * k / 5200); h1 = k * 74 / 100 + (sine(x * 900 / pw + 800) * k / 2100); h2 = k * 87 / 100 + (sine(x * 620 / pw + 80) * k / 2600);
	if (y >= h2) return WALL + 8; if (y >= h1) return WALL + 7; if (y >= h0) return WALL + 6;
	v = y + (x - pw / 2) * (x - pw / 2) / (pw * 3) ; c = v * 6 / (k * 70 / 100); return WALL + (c > 5 ? 5 : c);
}
void wall(void) { int x, y; for (y = clip.y; y < clip.y + clip.h; y++) for (x = clip.x; x < clip.x + clip.w; x++) { int a = behind_all(x, 2 * y, W, 2 * H), b = behind_all(x, 2 * y + 1, W, 2 * H); put(x, y, a == b ? ' ' : HALF, a, b); } }
char *fmt(char *b, const char *s, ...)
{
	va_list ap; char *o = b, t[12]; va_start(ap, s); for (; *s; s++) { const char *q; int w = 0, left = 0, n; char pad = ' '; if (*s != '%') { *o++ = *s; continue; } if (*++s == '-') left = 1, s++; if (*s == '0') pad = '0', s++; while (*s >= '0' && *s <= '9') w = w * 10 + *s++ - '0';
		if (*s == 's') q = va_arg(ap, char *); else if (*s == 'c') t[0] = va_arg(ap, int), t[1] = 0, q = t; else if (*s == 'd') { int v = va_arg(ap, int), g = v < 0; u32 u = g ? -v : v; char *p = t + 11; *p = 0; do *--p = '0' + u % 10; while (u /= 10); if (g) *--p = '-'; q = p; } else { *o++ = *s; continue; }
		n = w - (int)strlen(q); if (!left) while (n-- > 0) *o++ = pad; while (*q) *o++ = *q++; if (left) while (n-- > 0) *o++ = ' '; } *o = 0; va_end(ap); return b;
}
