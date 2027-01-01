/* The desktop itself: keys and mouse, windows, the bar at the top, the dock and the launcher. */
#include "desk.h"
__asm__(".pushsection .rodata.applets,\"a\"\n.balign 4\n.global applets\napplets: .word 9f-., desktop_main-., 0, 0\n9: .asciz \"desktop\", \"[-d] [-l] [-w 0..3] [PROGRAM]|a desktop in this terminal, with mouse and windows; -d: dark, -l: light, from now on\"\n.popsection\n");
#define NWIN 8
static struct win win[NWIN]; static struct win *order[NWIN]; static int nwin;	/* the last of order is in front */
int curx, cury, pasting; struct facts f; static struct termios was; static int raw_, ending, menu, prefix, moving, pick; static u32 toast_end; static char toast[80], line[64];
static struct win *held; static int hold, hx, hy, tapx, tapy; static u32 tapt;	/* what the mouse holds: 1 moves, 2 3 4 resizes, 5 belongs to the program */
void paint(void), begin(void), restore(void), forget(void), wall(void); int screen(void); void os(const char *);
const struct app *const app[NAPPS] = { &app_term, &app_files, &app_edit, &app_mon, &app_pins, &app_pics, &app_code, &app_set, &app_web, &app_plot, &app_store, &app_news, &app_cal, &app_calc, &app_notes };
int ends(const char *s, const char *w) { u32 a = strlen(s), b = strlen(w); return a >= b && !strcmp(s + a - b, w); }
static u32 ms(void) { struct ts t; sys(NR_clock_gettime, 1, &t); return (u32)t.s * 1000 + (u32)t.ns / 1000000; }
/* ---- windows ---- */
#define DOCKED APP_NEWS	/* the news and what comes behind them are only in the menu */
static int big(void) { return H >= 40 && W >= (DOCKED - 1) * 9 + 6 ? 2 : H >= 28 && W >= (DOCKED - 1) * 7 + 6; }	/* room for the large dock, 1: for one between */
int dock_h(void) { return big() == 2 ? 6 : big() ? 5 : 2; }
static int slot(void) { return big() == 2 ? 9 : big() ? 7 : 6; }
static int places(void) { return W >= DOCKED * slot() + 6 ? DOCKED : DOCKED - 1; }	/* the plots are only in the menu when there is no room for them */
static int placed(int i) { return i == APP_PLOT && places() < DOCKED ? APP_STORE : i; }
static int dock_w(void) { return places() * slot() + (big() ? 3 : 1); }
static struct win *front(void) { int i; for (i = nwin - 1; i >= 0; i--) if (!order[i]->min) return order[i]; return NULL; }
struct win *focused(void) { struct win *w = menu || prefix ? NULL : front(); return w && w->app == APP_CODE ? code_focus(w) : w; }
static int covered(void) { struct win *w = front(); return w && w->max; }
static void spot(struct win *w) { dirty(w->x, w->y, w->w + 2, w->h + 1); }
void redraw(struct win *w) { if (w->used && !w->min) dirty(w->x, w->y, w->w, w->h); }
static void bar(void) { dirty(0, 0, W, 1); }
static void dock(void) { dirty((W - dock_w()) / 2, H - dock_h(), dock_w(), dock_h()); }
void say(const char *m) { u32 n = strlen(m); if (n > 79) n = 79; memcpy(toast, m, n); toast[n] = 0; toast_end = now + 3500; dirty(0, H - dock_h() - 4, W, 3); }
void retitle(struct win *w, const char *t) { u32 n = 0; while (t[n] && n < 35) n++; if (n == 35) while (n && (t[n] & 0xc0) == 0x80) n--; if (strlen(w->title) == n && !strncmp(w->title, t, n)) return; memcpy(w->title, t, n); w->title[n] = 0; dirty(w->x, w->y, w->w, 1); bar(); }
static void raise_(struct win *w) { int i; struct win *o = front(); if (o == w) return; if (o) redraw(o); for (i = 0; order[i] != w; i++) ; for (; i < nwin - 1; i++) order[i] = order[i + 1]; order[nwin - 1] = w; w->min = 0; spot(w); bar(); dock(); }
static void fit(struct win *w)	/* stays reachable and has a sensible size */
{ if (w->w < 24) w->w = 24; if (w->h < 6) w->h = 6; if (w->w > W) w->w = W; if (w->h > H - 1) w->h = H - 1; if (w->x > W - 8) w->x = W - 8; if (w->x < 8 - w->w) w->x = 8 - w->w; if (w->y < 1) w->y = 1; if (w->y > H - 2) w->y = H - 2; }
static void maximise(struct win *w) { if (w->max) { w->x = w->was.x; w->y = w->was.y; w->w = w->was.w; w->h = w->was.h; w->max = 0; fit(w); } else { w->was = (struct box){ w->x, w->y, w->w, w->h }; w->x = 0; w->y = 1; w->w = W; w->h = H - 1; w->max = 1; } all(); }
static void minimise(struct win *w) { int i; spot(w); w->min = 1; for (i = 0; order[i] != w; i++) ; for (; i; i--) order[i] = order[i - 1]; order[0] = w; if (front()) redraw(front()); all(); }
struct win *launch(int a, const char *arg)
{
	int i, j; struct win *w = NULL; const struct app *p = app[a]; if (!arg && a != APP_TERM && a != APP_EDIT) for (i = 0; i < nwin; i++) if (order[i]->app == a) { raise_(order[i]); return front(); }
	if (arg && a == APP_CODE) for (i = 0; i < nwin; i++) if (order[i]->app == a) { raise_(order[i]); code_open(front(), arg); return front(); }
	if (arg && a == APP_PLOT) for (i = 0; i < nwin; i++) if (order[i]->app == a) { raise_(order[i]); plot_run(front(), arg); return front(); }
	for (i = 0; i < NWIN && !w; i++) if (!win[i].used) w = win + i; if (!w) { say("Eight windows are open: close one first."); return NULL; }
	memset(w, 0, sizeof *w); w->app = a; w->w = p->w; w->h = p->h; { int room = H - 1 - dock_h() - 1, side = W > 100 ? 8 : 2; if (w->h > room) w->h = room; if (w->w > W - side) w->w = W - side; j = nwin % 5; w->x = (W - w->w) / 2 + (j & 1 ? -1 : 1) * j * W / 24; w->y = 2 + (room - w->h) / 3 + j; if (w->y + w->h > 1 + room) w->y = 1 + room - w->h; if (w->x + w->w > W - 2) w->x = W - 2 - w->w; if (w->x < 0) w->x = 0; if (w->y < 1) w->y = 1; }
	fit(w); { const char *t = p->name; for (i = 0; t[i]; i++) w->title[i] = t[i]; } if (p->open && p->open(w, arg) < 0) { say("Not enough memory: close a window first."); return NULL; }
	w->used = 1; if (front()) redraw(front()); order[nwin++] = w; spot(w); bar(); dock(); return w;
}
void shut(struct win *w) { int i; if (!w->used) return; spot(w); if (held == w) held = NULL, hold = 0; if (app[w->app]->close) app[w->app]->close(w); w->used = 0; for (i = 0; i < nwin && order[i] != w; i++) ; for (nwin--; i < nwin; i++) order[i] = order[i + 1]; moving = 0; if (front()) redraw(front()); if (w->max || covered()) all(); bar(); dock(); }
static void ask_shut(struct win *w) { static struct win *asked; static u32 at; if (unsaved(w) && (asked != w || now - at > 5000)) { asked = w; at = now; say("Not saved. Ctrl-S saves; close again now to lose the changes."); } else shut(w); }
void quit(void) { static u32 asked; int i; for (i = 0; i < nwin; i++) if (unsaved(order[i]) && (!asked || now - asked > 5000)) { asked = now; raise_(order[i]); say("Not saved. Ctrl-S saves; quit again now to lose the changes."); return; } ending = 1; }
/* ---- the furniture ---- */
static int open_(int a) { int i, n = 0; for (i = 0; i < nwin; i++) n += order[i]->app == a; return n; }
static void draw_dock(void)	/* a dot below or beside the icon of a program that is open */
{
	int i, w = dock_w(), x = (W - w) / 2, y = H - dock_h(), n, z = big(), s = slot(); if (z == 1) { for (i = x + 1; i < x + w - 1; i++) dot(i, 2 * y + 1, DOCK); rounded(x, y + 1, w, 4, DOCK, DOCK); fill(x, y + 1, w, 1, DOCK); } else rounded(x, y, w, dock_h(), DOCK, DOCK); for (i = 0; i < places(); i++) { int a = placed(i); n = open_(a); if (z) { icon(x + 2 + i * s, y + 1, a, z == 1 ? 2 : 0); if (n) text(x + (z == 1 ? 5 : 6) + i * s - (n > 1), y + dock_h() - 1, n > 1 ? "\xe2\x80\xa2\xe2\x80\xa2" : "\xe2\x80\xa2", ACCENT, DOCK, 2); } else { icon(x + 1 + i * 6, y, a, 1); if (n) put(x + 5 + i * 6, y + 1, 0x2022, ACCENT, DOCK); } }
}
static void draw_bar(void)
{
	char b[80]; int n, x, i; struct win *w = front(); static const char *const s[] = { "\xe2\x96\x82", "\xe2\x96\x84", "\xe2\x96\x86" }; fill(0, 0, W, 1, BAR); put(1, 0, 0x25cf, ACCENT, BAR); put(2, 0, 0x25cf, DEEP, BAR); n = text(4, 0, "PicoLinux", BARTEXT | B, BAR, 20);
	if (W > 70 && w) text(n + 6, 0, app[w->app]->name, DIM, BAR, 20); fmt(b, "%s  %s", f.date, f.clock); n = strlen(b); text((W - n) / 2, 0, b, BARTEXT | B, BAR, 30);
	x = W - 2; put(x, 0, theme ? 0x25cb : 0x25cf, theme ? AMBER : AMBER, BAR); if (f.total > 0) { fmt(b, "%d%c free", f.total > 99999 ? (f.total - f.mem) >> 10 : f.total - f.mem, f.total > 99999 ? 'M' : 'K'); n = strlen(b); if (W < 70) b[n -= 5] = 0; x -= n + 3; text(x, 0, b, f.total - f.mem < 40 ? ACCENT : BARTEXT, BAR, n); }
	if (f.temp > 0) { fmt(b, "%d\xc2\xb0", f.temp); x -= 6; text(x, 0, b, f.temp > 65 ? ACCENT : BARTEXT, BAR, 5); } if (W > 60) { x -= 5; for (i = 0; i < 3; i++) text(x + i, 0, s[i], f.wifi > i ? LEAF : GREY, BAR, 1); }
}
static void draw_win(struct win *w)
{
	int on = !menu && !prefix && w == front(), t = on ? FRAME : IDLE, i = on ? FRAMETEXT : IDLETEXT, n; char b[40]; const char *s = w->title;
	if (!w->max) { if (w->x + w->w + 2 > clip.x && w->x < clip.x + clip.w) shadow(w->x, w->y, w->w, w->h); rounded(w->x, w->y, w->w, 1, t, t); } else fill(w->x, w->y, w->w, 1, t);
	if (unsaved(w)) fmt(b, "%s \xe2\x80\xa2", s), s = b; { const char *p; n = 0; for (p = s; *p; p++) n += (*p & 0xc0) != 0x80; } { int x = (w->w - n) / 2; if (x + n > w->w - 13) x = w->w - 13 - n; if (x < 2) x = 2; text(w->x + x, w->y, s, i | (on ? B : 0), t, w->w - 13); }
	put(w->x + w->w - 9, w->y, 0x2013, i, t); put(w->x + w->w - 6, w->y, w->max ? 0x25ab : 0x25a1, i, t); put(w->x + w->w - 3, w->y, 0xd7, on ? ACCENT : i, t);
	{ struct box c = clip; int x1 = c.x + c.w, y1 = c.y + c.h; if (clip.x < w->x) clip.x = w->x; if (clip.y <= w->y) clip.y = w->y + 1; if (x1 > w->x + w->w) x1 = w->x + w->w; if (y1 > w->y + w->h) y1 = w->y + w->h; clip.w = x1 - clip.x; clip.h = y1 - clip.y; if (clip.w > 0 && clip.h > 0) app[w->app]->draw(w, w->x, w->y + 1, w->w, w->h - 1); clip = c; }
}
#define PER (W >= 74 ? 6 : 5)	/* programs in a row */
#define MW (PER * 11 + 6)
#define MH ((NAPPS + PER - 1) / PER * 6 + 5)
static void menu_box(int *x, int *y) { *x = (W - MW) / 2; *y = 1 + (H - 1 - MH) / 3; if (*y < 1) *y = 1; if (*x < 0) *x = 0; }
static void spot_menu(void) { int x, y; menu_box(&x, &y); dirty(x, y, MW + 2, MH + 1); }
static int named(void)	/* the program whose name begins like the line, three letters at least; or -1 */
{ int i, j; for (i = 0; i < NAPPS; i++) { for (j = 0; line[j] && (line[j] | 32) == (app[i]->name[j] | 32); j++) ; if (j > 2 && !line[j]) return i; } return -1; }
static void draw_menu(void)
{
	int x, y, i, on = line[0] ? named() : pick; menu_box(&x, &y); shadow(x, y, MW, MH); rounded(x, y, MW, MH, SIDE, SIDE); fill(x + 3, y + 1, MW - 6, 1, FIELD); i = text(x + 4, y + 1, line[0] ? line : "Type a command, or choose", line[0] ? TEXT : DIM, FIELD, MW - 9); if (line[0]) curx = x + 4 + i, cury = y + 1; else curx = x + 4, cury = y + 1;
	for (i = 0; i < NAPPS; i++) { int cx = x + 3 + i % PER * 11, cy = y + 3 + i / PER * 6; const char *s = app[i]->name; if (i == on) fill(cx, cy + 4, 11, 1, SELECT); icon(cx + 1, cy, i, 0); text(cx + (11 - strlen(s)) / 2, cy + 4, s, i == on ? SELTEXT | B : TEXT, -1, 11); }
	text(x + 3, y + MH - 1, "Enter opens   Esc closes", DIM, SIDE, 26); text(x + MW - 12, y + MH - 1, "Quit  F10", ACCENT | B, SIDE, 9);
}
static void draw_hint(void)
{
	static const char *const h[] = { "1-9 0", "open", "n", "next", "m", "min", "x", "max", "a", "arrange", "c", "close", "t", "theme", "Space", "all", "q", "quit", "v", "paste" }; int i, x = 1; fill(0, H - 1, W, 1, DEEP);
	if (moving) { text(1, H - 1, "Arrows move, Shift and arrows or + - < > change the size, Enter ends", WHITE | B, DEEP, W - 2); return; } for (i = 0; i < (W > 90 ? 20 : 18); i += 2) { x += text(x, H - 1, h[i], WHITE | B, DEEP, W - x) + 1; x += text(x, H - 1, h[i + 1], BLUSH, DEEP, W - x) + 2; }
}
void layers(void)	/* from the back to the front; what a window hides completely is not painted */
{
	int i, first = 0; for (i = nwin - 1; i > 0; i--) { struct win *w = order[i]; if (!w->min && clip.y > w->y && clip.y + clip.h <= w->y + w->h && clip.x >= w->x && clip.x + clip.w <= w->x + w->w) { first = i; break; } } if (!first) wall(); 
	for (i = first; i < nwin; i++) { struct win *w = order[i]; if (!w->min && clip.y <= w->y + w->h && clip.y + clip.h > w->y) draw_win(w); }
	if (!covered() && clip.y + clip.h > H - dock_h()) draw_dock(); if (!clip.y) draw_bar(); if (menu) draw_menu(); if ((prefix || moving) && clip.y + clip.h == H) draw_hint();
	if (toast[0]) { int n = strlen(toast), x = (W - n) / 2 - 2; if (x < 0) x = 0; rounded(x, H - dock_h() - 4, n + 4 > W ? W : n + 4, 3, DEEP, DEEP); text(x + 2, H - dock_h() - 3, toast, WHITE | B, DEEP, W - 4); }
}
/* ---- facts ---- */
#ifdef ONPC
static int centi(void) { static u32 r = 7; r = r * 1103515245 + 12345; return 3140 + (r >> 16) % 160; } int volts(int p) { return 1000 * (p - 25) + centi() % 90; } int level(u32 pin) { static const u32 v = 0x00140a51; return v >> pin & 1; }
#else
#define ADC 0x400a0000u
static u32 adc(u32 ch) { u32 i, n = 1000000, s = 0; R32(0x40023000) = 1; while (!(R32(0x40020008) & 1) && n--) ; for (i = 0; i < 16; i++) { R32(ADC) = 1 | 2 | ch << 12; for (n = 100000; !(R32(ADC) & 1 << 8) && n; n--) ; R32(ADC + 0x2000) = 1 << 2; for (n = 100000; !(R32(ADC) & 1 << 8) && n; n--) ; s += R32(ADC + 4) & 4095; } return s / 16; }
int volts(int p) { return adc(p - 26) * 3300 / 4096; }
static int centi(void) { u32 ch = R32(0x40000004) & 1 ? 4 : 8; adc(ch); return 2700 - ((int)(adc(ch) * 805664 / 1000) - 706000) * 100 / 1721; }
int level(u32 pin) { return R32(0xd0000004) >> pin & 1; }
#endif
int centidegrees(void) { return centi(); }
static void copy(char *d, const char *s, int max) { while (*s && *s != '\n' && --max > 0) *d++ = *s++; *d = 0; }
static u32 field(const char *b, const char *name) { const char *p = strstr(b, name); if (!p) return 0; p += strlen(name); while (*p == ' ') p++; return num(p, NULL); }
static void facts(void)
{
	static u32 idle0, all0; static u8 turn; static const char day[] = "SunMonTueWedThuFriSat", mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec"; char b[1024], rule[80]; long n; struct facts o = f; struct ts t; struct when w;
	sys(NR_clock_gettime, 0, &t); when((u32)t.s, tzrule(rule), &w); fmt(f.clock, "%02d:%02d", w.h, w.mi); { char a[4], c[4]; memcpy(a, day + 3 * w.wd, 3); memcpy(c, mon + 3 * ((w.mo + 11) % 12), 3); a[3] = c[3] = 0; fmt(f.date, "%s %d %s", a, w.d, c); }
	if ((n = load("/proc/meminfo", b, sizeof b - 1)) > 0) { b[n] = 0; f.total = field(b, "MemTotal:"); f.mem = f.total - field(b, "MemFree:"); } sys(NR_clock_gettime, 1, &t); f.up = t.s;
	if ((n = load("/proc/stat", b, sizeof b - 1)) > 0) { u32 v[8] = { 0 }, s = 0, i; const char *p = b + 4; b[n] = 0; for (i = 0; i < 8; i++) { while (*p == ' ') p++; v[i] = num(p, &p); s += v[i]; } i = v[3] + v[4]; if (all0 && s > all0) f.cpu = 100 - (i - idle0) * 100 / (s - all0); if (f.cpu > 100 || f.cpu < 0) f.cpu = 0; idle0 = i; all0 = s; }
	if (!(turn & 1)) f.temp = (centi() + 50) / 100; if (!(turn++ & 3)) { char *p; b[0] = 0; n = pico("net", b, 512); f.wifi = 0; f.net[0] = f.ip[0] = 0; if (n > 0) { if ((p = strstr(b, "Wi-Fi: "))) copy(f.net, p + 7, sizeof f.net); if ((p = strstr(b, "address: "))) copy(f.ip, p + 9, sizeof f.ip); if (strstr(b, ", connected")) { p = strstr(b, "signal: -"); n = p ? num(p + 9, NULL) : 60; f.wifi = n < 62 ? 3 : n < 75 ? 2 : 1; } } else copy(f.net, "no radio", 20); }
	if (memcmp(&o.temp, &f.temp, sizeof o)) { o.up = f.up; o.cpu = f.cpu; if (memcmp(&o, &f, sizeof o)) bar(); }
}
/* ---- keys and mouse ---- */
static void menu_on(int on) { if (menu == on) return; menu = on; line[0] = 0; spot_menu(); if (front()) redraw(front()); }
static void next_(void) { if (nwin) { int i; for (i = 0; i < nwin; i++) if (order[i] != front()) { raise_(order[i]); return; } } }
static void other_theme(void) { set_theme(!theme); keep_settings(); }
static void hint_line(void) { dirty(0, H - 1, W, 1); }
static void arrange(void)	/* all windows side by side */
{ int i, n = 0, k = 0, c, r, h = H - 2 - dock_h(); for (i = 0; i < nwin; i++) n += !order[i]->min; if (!n) return; c = n < 2 ? 1 : n < 5 ? 2 : 3; r = (n + c - 1) / c; for (i = 0; i < nwin; i++) { struct win *w = order[i]; int a = k / c, b = k % c, m = a == r - 1 ? n - a * c : c; if (w->min) continue; w->max = 0; w->x = 1 + b * (W - 1) / m; w->y = 1 + a * h / r; w->w = (W - 1) / m - 3; w->h = h / r - 1; fit(w); k++; } all(); }
static void act(int k)
{
	struct win *w = front(); switch (k) { case ' ': case K_F1: menu_on(!menu); break; case 'n': case K_F1 + 1: case 9: next_(); break; case 'm': case K_F1 + 2: if (w) minimise(w); break; case 'c': case K_F1 + 3: if (w) ask_shut(w); break; case 'x': case K_F1 + 4: if (w) maximise(w); break;
	case 'r': case K_F1 + 5: if (w && !w->max) moving = 1, hint_line(); break; case 'a': case K_F1 + 6: arrange(); break; case 't': case K_F1 + 8: other_theme(); break; case 'v': if (w) app[w->app]->key(w, w->app == APP_TERM || w->app == APP_WEB || w->app == APP_STORE || w->app == APP_NEWS ? K_INS | K_SHIFT : 22); break; case 'q': case K_F1 + 9: quit(); break; default: if (k >= '0' && k <= '9') launch((k + 1) % 10, NULL); }
}
static void key(int k)
{
	struct win *w = front(); int base = k & 0x1ffff; u32 n = strlen(line);
	if (pasting && w && !menu) { app[w->app]->key(w, k); return; }
	if (moving && w) { int d = base == K_LEFT || base == '<' ? 0 : base == K_RIGHT || base == '>' ? 1 : base == K_UP || base == '-' ? 2 : base == K_DOWN || base == '+' ? 3 : -1, size = k & K_SHIFT || base < 128; if (d < 0) { moving = 0; hint_line(); dock(); return; } spot(w); if (!size) { if (d < 2) w->x += d ? 2 : -2; else w->y += d == 3 ? 1 : -1; } else if (d < 2) w->w += d ? 2 : -2; else w->h += d == 3 ? 1 : -1; fit(w); spot(w); return; }
	if (prefix) { prefix = 0; hint_line(); dock(); if (w) redraw(w); if (k == 0x1d) { if (w) app[w->app]->key(w, k); } else act(k | (k < 128 && k >= 'A' && k <= 'Z' ? 32 : 0)); return; } if (k == 0x1d) { menu_on(0); prefix = 1; hint_line(); if (w) redraw(w); return; }
	if (k >= K_F1 && k <= K_F1 + 9 && k != K_F1 + 7 && !(k == K_F1 + 4 && w && w->app == APP_CODE && !menu)) { act(k); return; }
	if (menu) {
		if (k == 27) menu_on(0); else if (k == '\r') { char c[64]; int a = named(); memcpy(c, line, 64); menu_on(0); if (a >= 0) launch(a, NULL); else if (c[0]) term_run(c, c); else launch(pick, NULL); } else if (n && (k == 127 || k == 8)) line[n - 1] = 0; else if (k >= 32 && k < 127 && n < 38 && (n || k != ' ')) { if (!n && k >= '0' && k <= '9') { menu_on(0); launch((k + 1) % 10, NULL); return; } line[n] = k; line[n + 1] = 0; }
		else if (!n) { if (k == K_RIGHT || k == 9) pick++; else if (k == K_LEFT || k == K_BTAB) pick--; else if (k == K_DOWN || k == K_UP) pick += k == K_DOWN ? PER : -PER; pick = pick < 0 ? NAPPS - 1 : pick >= NAPPS ? k == K_DOWN || k == K_UP ? NAPPS - 1 : 0 : pick; } spot_menu(); return; }
	if (w) app[w->app]->key(w, k); else if (k == '\r' || k == ' ') menu_on(1);
}
static struct win *under(int x, int y, int *part)	/* part: 1 title, 2 right edge, 3 lower edge, 4 the corner, 5 inside */
{ int i; for (i = nwin - 1; i >= 0; i--) { struct win *w = order[i]; int r = x >= w->x + w->w, b = y == w->y + w->h; if (w->min || x < w->x || y < w->y || x >= w->x + w->w + 2 || y > w->y + w->h) continue; if (w->max && (r || b)) continue; if ((r && y == w->y) || (b && x < w->x + 2)) continue; *part = b && x >= w->x + w->w - 1 ? 4 : r && y >= w->y + w->h - 1 ? 4 : b ? 3 : r ? 2 : y == w->y ? 1 : 5; return w; } return NULL; }
static void mouse(int what, int x, int y)
{
	struct win *w; int part = 0, i; if (x < 0) x = 0; if (y < 0) y = 0; if (x >= W) x = W - 1; if (y >= H) y = H - 1;
	if (hold && (what == MOVE || what == UP)) { w = held; if (hold == 5) { if (app[w->app]->mouse) app[w->app]->mouse(w, what, x - w->x, y - w->y - 1); } else if (what == MOVE && !w->max && (x != hx || y != hy)) { spot(w); if (hold == 1) w->x += x - hx, w->y += y - hy; else { if (hold != 3) w->w += x - hx; if (hold != 2) w->h += y - hy; } hx = x; hy = y; fit(w); spot(w); } if (what == UP) hold = 0, held = NULL; return; }
	if (what == MOVE || what == UP) return; if (what == DOWN) { if (now - tapt < 400 && x == tapx && y == tapy) what = TWICE, tapt = 0; else tapt = now; tapx = x; tapy = y; if (moving || prefix) moving = prefix = 0, hint_line(), dock(); if (toast[0] && y >= H - dock_h() - 4 && y < H - dock_h() - 1) toast_end = now; }
	if (menu && what <= UP + 3) { int mx, my; if (what == WHEELUP || what == WHEELDOWN) return; menu_box(&mx, &my); x -= mx; y -= my; if (x < 0 || y < 0 || x >= MW || y >= MH) { menu_on(0); return; } if (y == MH - 1 && x > MW - 14) { quit(); return; } if (y >= 3 && y < MH - 2 && x >= 3 && x < MW - 3) { i = (y - 3) / 6 * PER + (x - 3) / 11; if (i >= NAPPS) return; menu_on(0); launch(i, NULL); } return; }
	if (!y) { if (what == WHEELUP || what == WHEELDOWN) return; if (x < 14) menu_on(1); else if (x >= W - 3) other_theme(); else if (x > W / 2 - 10 && x < W / 2 + 10) launch(APP_CAL, NULL); else if (x > W * 2 / 3) launch(x > W - 20 ? APP_MON : APP_SET, NULL); return; }
	if (!covered() && y >= H - dock_h() && (i = x - (W - dock_w()) / 2) >= 0 && i < dock_w()) { int a = (i - 1) / slot(); if (what == WHEELUP || what == WHEELDOWN || a >= places()) return; a = placed(a); for (i = nwin - 1; i >= 0; i--) if (order[i]->app == a) break; if (i < 0 || what == TWICE) launch(a, NULL); else if (order[i] == front()) minimise(order[i]); else raise_(order[i]); return; }
	if (!(w = under(x, y, &part))) return; if (what == WHEELUP || what == WHEELDOWN) { if (part == 5 && app[w->app]->mouse) app[w->app]->mouse(w, what, x - w->x, y - w->y - 1); return; }
	raise_(w); if (part == 1) { i = w->x + w->w - 1 - x; if (i < 4 && i > 0) { ask_shut(w); return; } if (i >= 4 && i < 7) { maximise(w); return; } if (i >= 7 && i < 10) { minimise(w); return; } if (what == TWICE) { maximise(w); return; } } held = w; hold = part; hx = x; hy = y; if (part == 5 && app[w->app]->mouse) app[w->app]->mouse(w, what, x - w->x, y - w->y - 1);
}
void relay(void) { int i; for (i = 0; i < nwin; i++) { struct win *w = order[i]; if (w->max) w->w = W, w->h = H - 1; fit(w); } all(); }	/* the dock has another height */
static u8 in[256]; static u32 nin;
static int parse(int last)	/* takes one key or mouse event from the front of in; 0: it is not complete */
{
	u32 i, c = in[0], n = 1; if (!nin) return 0;
	if (c == 27) {
		if (nin == 1) { if (!last) return 0; key(27); } else if (in[1] == '[' || in[1] == 'O') {
			int p[4] = { 0 }, np = 0, k = 0, m; if (nin == 2) { if (!last) return 0; key(K_ALT | in[1]); n = 2; goto out; } i = 2; if (in[1] == '[') { if (in[2] == '<') i++; for (; i < nin && in[i] < 64; i++) { if (in[i] == ';') { if (np < 3) np++; } else if (in[i] >= '0' && in[i] <= '9' && p[np] < 9999) p[np] = p[np] * 10 + in[i] - '0'; } } if (i >= nin) { if (last || nin > 40) nin = 0; return 0; } n = i + 1; c = in[i];
			if (in[2] == '<' && in[1] == '[') { int b = p[0], x = p[1] - 1, y = p[2] - 1; if (b & 64) mouse(b & 1 ? WHEELDOWN : WHEELUP, x, y); else if (c == 'm') mouse(UP, x, y); else if (b & 32) { if ((b & 3) != 3) mouse(MOVE, x, y); } else if (!(b & 3)) mouse(DOWN, x, y); goto out; }
			m = in[1] == '[' && p[1] > 1 && p[1] < 9 ? p[1] - 1 : 0; m = (m & 1 ? K_SHIFT : 0) | (m & 2 ? K_ALT : 0) | (m & 4 ? K_CTRL : 0);
			switch (c) { case 'c': if (in[2] == '>' && !blocks && p[0] == 1 && p[1] == 95) mac = 1, relay(); break; case 'A': k = K_UP; break; case 'B': k = K_DOWN; break; case 'C': k = K_RIGHT; break; case 'D': k = K_LEFT; break; case 'H': k = K_HOME; break; case 'F': k = K_END; break; case 'Z': k = K_BTAB; break; case 'P': case 'Q': case 'R': case 'S': k = K_F1 + c - 'P'; break; case 'M': k = '\r'; break;
			case '~': i = p[0]; if (i == 200 || i == 201) pasting = i == 200; else k = i == 1 || i == 7 ? K_HOME : i == 4 || i == 8 ? K_END : i == 2 ? K_INS : i == 3 ? K_DEL : i == 5 ? K_PGUP : i == 6 ? K_PGDN : i >= 11 && i <= 15 ? K_F1 + (int)i - 11 : i >= 17 && i <= 21 ? K_F1 + (int)i - 12 : i == 23 || i == 24 ? K_F1 + (int)i - 13 : 0; } if (k) key(k | m);
		} else if (in[1] == 27) key(27); else { n = 2; if (in[1] < 128) key(K_ALT | in[1]); }
	} else if (c >= 0xc0) { u32 need = c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4; if (nin < need) { if (!last) return 0; need = nin; } c &= 63 >> (need - 1); for (i = 1; i < need; i++) c = c << 6 | (in[i] & 63); n = need; if (c < 0x3000 && c > 127) key(c); } else if (c < 128) key(c == '\n' && !pasting ? '\r' : c == '\n' ? '\r' : c);
out:	if (n > nin) n = nin; memmove(in, in + n, nin - n); nin -= n; return 1;
}
/* ---- beginning and end ---- */
static void leave(int sig) { if (raw_) { restore(); sys(NR_ioctl, 0, 0x5402, &was); raw_ = 0; } if (sig) sys(NR_exit, 128 + sig); }
int put_file(const char *p, const char *b, u32 n) { int fd = sys(NR_open, p, 01101, 0644); long r; if (fd < 0) return fd; r = sys(NR_write, fd, b, n); sys(NR_close, fd); return r == (long)n ? 0 : -1; }	/* a small file, without a word on the screen when it fails */
static char *mine(char *p) { const char *h = env("HOME"); fmt(p, "%s/.desktop", h && strlen(h) < 80 ? h : "/root"); return p; }	/* what each person has chosen: dark or light, the wallpaper */
static void settings(void) { char b[16], p[96]; long n = load(mine(p), b, 15); if (n < 2) return; if (b[0] == '1') theme = 1; if (b[1] >= '0' && b[1] <= '2') wallpaper = b[1] - '0'; if (b[2] >= '0' && b[2] <= '2') blocks = b[2] - '0', mac = blocks == 1; }
void keep_settings(void) { char b[8], p[96]; fmt(b, "%d%d%d\n", theme, wallpaper, blocks); put_file(mine(p), b, 4); }
int desktop_main(int c, char **v)
{
	struct termios t; int i, n, start = -1, chosen = 0; u32 tick, last = 0; settings(); for (i = 1; i < c; i++) if (!strcmp(v[i], "-l") || !strcmp(v[i], "-d")) theme = v[i][1] == 'l', chosen = 1; else if (!strcmp(v[i], "-w") && i + 1 < c && v[i + 1][0] >= '0' && v[i + 1][0] <= '3') wallpaper = v[++i][0] - '0', chosen = 1; else if (v[i][0] != '-') { for (n = 0; n < NAPPS; n++) { int j; for (j = 0; v[i][j] && (v[i][j] | 32) == (app[n]->name[j] | 32); j++) ; if (j && !v[i][j] && start < 0) start = n; } if (start < 0) return usage(); } else return usage();
	if (env("DESKTOP")) return bad("this is a window of the desktop already"); if (!term(0, &was) || !term(1, NULL)) return bad("this needs a terminal; with ssh, use ssh -t"); if (screen() < 0) return bad("not enough memory");
	{ static const u8 s[] = { 1, 2, 3, 4, 6, 7, 8, 11, 15 }; u32 sa[5] = { (u32)leave, 0, 0, 0, 0 }; for (i = 0; i < (int)sizeof s; i++) sys(NR_sigaction, s[i], sa, 0, 8); sa[0] = 1; sys(NR_sigaction, 13, sa, 0, 8); }
	t = was; t.i = 0; t.o &= ~1; t.l = 0; t.c |= 0x30; t.cc[6] = 1; t.cc[5] = 0; now = ms(); if (chosen) keep_settings(); set_theme(theme); raw_ = 1; sys(NR_ioctl, 0, 0x5404, &t); begin(); forget(); facts(); tick = now; if (start >= 0) launch(start, NULL); else pick = 0;
	while (!ending) {
		struct { int fd; short want, got; } p[NWIN + 1]; struct win *of[NWIN + 1]; int wait; now = ms(); if (toast[0] && (int)(now - toast_end) >= 0) toast[0] = 0, dirty(0, H - dock_h() - 4, W, 3);
		if (now - tick >= 1000) { tick = now; facts(); for (i = 0; i < nwin; i++) if (app[order[i]->app]->tick && !order[i]->min) app[order[i]->app]->tick(order[i]); if ((i = screen())) { if (i < 0) break; forget(); held = NULL; hold = 0; for (i = 0; i < nwin; i++) { struct win *w = order[i]; if (w->max) w->w = W, w->h = H - 1; fit(w); } os("\033[0m\033[2J"); } }
		n = 1; p[0].fd = 0; p[0].want = 1; p[0].got = 0; for (i = 0; i < nwin; i++) { struct win *w = order[i]->app == APP_CODE ? code_out(order[i]) : order[i]->app == APP_TERM || order[i]->app == APP_WEB || order[i]->app == APP_STORE || order[i]->app == APP_NEWS ? order[i] : NULL; if (!w && order[i]->app == APP_PLOT && plot_fd(order[i]) >= 0) { p[n].fd = plot_fd(order[i]); p[n].want = 1; p[n].got = 0; of[n++] = order[i]; } if (w && term_fd(w) >= 0) { p[n].fd = term_fd(w); p[n].want = 1; p[n].got = 0; of[n++] = w; } }
		wait = sys(NR_poll, p, n, 0); if (wait <= 0 || ms() - last > 60) { curx = -1; paint(); last = ms(); } if (wait <= 0) { wait = nin ? 50 : 1000 - (int)(ms() - tick); if (wait < 1) wait = 1; wait = sys(NR_poll, p, n, wait); } now = ms();
		if (wait <= 0) { if (nin) while (parse(1)) ; continue; }
		for (i = 1; i < n; i++) if (p[i].got) { if (of[i]->app == APP_PLOT) plot_feed(of[i]); else term_feed(of[i]); }
		if (p[0].got) { long r = sys(NR_read, 0, in + nin, sizeof in - nin); if (r == 0 || (r < 0 && r != -4 && r != -11)) break; if (r > 0) nin += r; while (!ending && parse(0)) ; if (nin == sizeof in) nin = 0; }
	}
	while (nwin) shut(order[0]); leave(0); return 0;
}
