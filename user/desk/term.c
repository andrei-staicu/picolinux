/* A window with a terminal in it: what xterm understands and shells, nano, less and top use. The programs get a real
 * terminal, a pseudo terminal of the kernel; there are four of them. */
#include "desk.h"
#define HIST 3684
#define NPAR 12
struct vt { cell *g, *other; u32 bytes; short w, h, cx, cy, sx, sy, top, bot; u8 fg, bg, attr, sfg, sbg, sattr; u8 hide, app, wrap, insert, graph, inv, state, np, priv, dead, uleft; u32 uc; short p[NPAR]; int fd, pid; char osc[90]; struct form *form; u8 nosc, last, mouse; u32 hn; int back; short ma, mz; char cmd[80], hist[HIST]; };
_Static_assert(sizeof(struct vt) <= 4096, "a page");
#define V(w) ((struct vt *)(w)->data)	/* ma and mz: the cells between which the mouse has chosen text; the same twice: nothing */
#define DEF_FG TEXT
#define DEF_BG PAGE
/* A program can turn its window into a small form with labels, bars and buttons; share/lyne/window.lyne does it for
 * PicoLyne. It prints ESC ] 7777 ; and one of
 *	w;TITLE   l;NAME;TEXT   g;NAME;PERCENT   b;NAME;TEXT   x
 * and BEL. The same name again changes what is there. A button that is pressed arrives as its name on a line of input. */
struct form { int n, sel; struct item { u8 kind, x, y, w; char id[16], text[44]; } i[40]; };
_Static_assert(sizeof(struct form) <= 4096, "a page");
static cell blank(struct vt *t) { cell c = { ' ', t->fg, t->inv ? DEF_BG : t->bg }; return c; }
static void wipe(struct vt *t, int from, int to) { cell c = blank(t); for (; from < to; from++) t->g[from] = c; }
static void keep(struct vt *t)	/* the line that leaves at the top goes to the history, as text */
{
	char b[260]; int i, n = t->w, k = 0; while (n && t->g[n - 1].ch == ' ') n--; for (i = 0; i < n && k < 250; i++) { u32 c = CHAR(t->g[i].ch); if (c < 128) b[k++] = c; else if (c < 2048) b[k++] = 192 | c >> 6, b[k++] = 128 | (c & 63); else b[k++] = 224 | c >> 12, b[k++] = 128 | (c >> 6 & 63), b[k++] = 128 | (c & 63); }
	b[k++] = '\n'; if (t->hn + k > HIST) { u32 cut = t->hn + k - HIST + 300; while (cut < t->hn && t->hist[cut - 1] != '\n') cut++; if (cut > t->hn) cut = t->hn; memmove(t->hist, t->hist + cut, t->hn - cut); t->hn -= cut; } memcpy(t->hist + t->hn, b, k); t->hn += k; if (t->back) t->back++;
}
static void up(struct vt *t, int top, int n) { int w = t->w; if (n > t->bot - top + 1) n = t->bot - top + 1; if (!top && !t->other && t->bot == t->h - 1 && n == 1) keep(t); memmove(t->g + top * w, t->g + (top + n) * w, (t->bot - top + 1 - n) * w * sizeof(cell)); wipe(t, (t->bot + 1 - n) * w, (t->bot + 1) * w); }
static void down(struct vt *t, int top, int n) { int w = t->w; if (n > t->bot - top + 1) n = t->bot - top + 1; memmove(t->g + (top + n) * w, t->g + top * w, (t->bot - top + 1 - n) * w * sizeof(cell)); wipe(t, top * w, (top + n) * w); }
static void newline(struct vt *t) { if (t->cy == t->bot) up(t, t->top, 1); else if (t->cy < t->h - 1) t->cy++; }
static void show(struct vt *t, u32 c)
{
	static const u16 lines[] = { 0x25c6, 0x2592, 0x2409, 0x240c, 0x240d, 0x240a, 0xb0, 0xb1, 0x2424, 0x240b, 0x2518, 0x2510, 0x250c, 0x2514, 0x253c, 0x23ba, 0x23bb, 0x2500, 0x23bc, 0x23bd, 0x251c, 0x2524, 0x2534, 0x252c, 0x2502, 0x2264, 0x2265, 0x3c0, 0x2260, 0xa3, 0xb7 };
	cell *q; if (t->graph && c >= '`' && c <= '~') c = lines[c - '`']; if (t->wrap) { t->cx = 0; newline(t); t->wrap = 0; } q = t->g + t->cy * t->w + t->cx; if (t->insert) memmove(q + 1, q, (t->w - t->cx - 1) * sizeof *q);
	q->ch = (c < 0x7f ? c : plain(c)) | t->attr << 14; q->fg = t->inv ? t->bg : t->fg; q->bg = t->inv ? t->fg : t->bg; if (t->cx < t->w - 1) t->cx++; else t->wrap = 1;
}
static int cube(int i) { static const u8 l[] = { 0, 1, 1, 2, 3, 3 }; if (i < 16) return i; if (i > 231) { i = (i - 232) / 6; return CUBE + i * 21; } i -= 16; return CUBE + l[i / 36] * 16 + l[i / 6 % 6] * 4 + l[i % 6]; }
static int ours(struct vt *t, int i)	/* the colours that our own programs use follow dark and light; those of a picture stay */
{ static const u8 c[] = { 204, ACCENT, 214, AMBER, 114, LEAF, 75, SKY, 80, 6, 203, 1, 236, FIELD, 238, DOCK, 240, DIM, 245, DIM, 252, TEXT, 255, TEXT }; u32 k; if (t->np != 6 || t->p[0] != 38) for (k = 0; k < sizeof c; k += 2) if (c[k] == i) return c[k + 1]; return cube(i); }
static void sgr(struct vt *t)
{
	int i, n = t->np ? t->np : 1; for (i = 0; i < n; i++) { int v = t->p[i] < 0 ? 0 : t->p[i];
		if (!v) t->fg = DEF_FG, t->bg = DEF_BG, t->attr = 0, t->inv = 0; else if (v == 1) t->attr |= 1; else if (v == 4) t->attr |= 2; else if (v == 7) t->inv = 1; else if (v == 22) t->attr &= ~1; else if (v == 24) t->attr &= ~2; else if (v == 27) t->inv = 0; else if (v == 2) t->fg = DIM;
		else if (v >= 30 && v < 38) t->fg = v - 30; else if (v >= 40 && v < 48) t->bg = v - 40; else if (v == 39) t->fg = DEF_FG; else if (v == 49) t->bg = DEF_BG; else if (v >= 90 && v < 98) t->fg = v - 82; else if (v >= 100 && v < 108) t->bg = v - 92;
		else if ((v == 38 || v == 48) && i + 2 < n && t->p[i + 1] == 5) { int c = ours(t, t->p[i + 2] & 255); if (v == 38) t->fg = c; else t->bg = c; i += 2; } else if ((v == 38 || v == 48) && i + 4 < n && t->p[i + 1] == 2) { int c = CUBE + (t->p[i + 2] >> 6) * 16 + (t->p[i + 3] >> 6) * 4 + (t->p[i + 4] >> 6); if (v == 38) t->fg = c; else t->bg = c; i += 4; } }
}
static void answer(struct vt *t, const char *s) { if (t->fd >= 0) sys(NR_write, t->fd, s, strlen(s)); }
static void other(struct vt *t, int on)	/* the second screen of nano and less */
{ if (on && !t->other) { cell *n = get(t->bytes); if (!n) return; t->other = t->g; t->g = n; t->sx = t->cx; t->sy = t->cy; wipe(t, 0, t->w * t->h); } else if (!on && t->other) { giveback(t->g, t->bytes); t->g = t->other; t->other = NULL; t->cx = t->sx; t->cy = t->sy; } t->top = 0; t->bot = t->h - 1; }
static int lim(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
static void csi(struct vt *t, int c)
{
	int a = t->np && t->p[0] > 0 ? t->p[0] : 1, b = t->np > 1 && t->p[1] > 0 ? t->p[1] : 1, z = t->np && t->p[0] > 0 ? t->p[0] : 0, w = t->w, at = t->cy * w + t->cx, i; cell *row = t->g + t->cy * w; if (c != 'm') t->wrap = 0;
	if (t->priv == '?') { if (c == 'h' || c == 'l') for (i = 0; i < t->np; i++) { int v = t->p[i], on = c == 'h'; if (v == 25) t->hide = !on; else if (v == 1) t->app = on; else if (v == 1000 || v == 1002) t->mouse = on; else if (v == 1049 || v == 47 || v == 1047) other(t, on); } return; } if (t->priv) return;
	switch (c) {
	case 'A': t->cy = lim(t->cy - a, t->cy >= t->top ? t->top : 0, t->h - 1); break; case 'B': case 'e': t->cy = lim(t->cy + a, 0, t->cy <= t->bot ? t->bot : t->h - 1); break; case 'C': case 'a': t->cx = lim(t->cx + a, 0, w - 1); break; case 'D': t->cx = lim(t->cx - a, 0, w - 1); break;
	case 'E': t->cy = lim(t->cy + a, 0, t->h - 1); t->cx = 0; break; case 'F': t->cy = lim(t->cy - a, 0, t->h - 1); t->cx = 0; break; case 'G': case '`': t->cx = lim(a - 1, 0, w - 1); break; case 'd': t->cy = lim(a - 1, 0, t->h - 1); break; case 'H': case 'f': t->cy = lim(a - 1, 0, t->h - 1); t->cx = lim(b - 1, 0, w - 1); break;
	case 'J': if (z == 0) wipe(t, at, w * t->h); else if (z == 1) wipe(t, 0, at + 1); else wipe(t, 0, w * t->h); break; case 'K': wipe(t, z == 0 ? at : at - t->cx, z == 1 ? at + 1 : at - t->cx + w); break;
	case 'L': if (t->cy >= t->top && t->cy <= t->bot) down(t, t->cy, a), t->cx = 0; break; case 'M': if (t->cy >= t->top && t->cy <= t->bot) up(t, t->cy, a), t->cx = 0; break; case 'S': up(t, t->top, a); break; case 'T': down(t, t->top, a); break;
	case 'P': a = lim(a, 1, w - t->cx); memmove(row + t->cx, row + t->cx + a, (w - t->cx - a) * sizeof(cell)); wipe(t, at - t->cx + w - a, at - t->cx + w); break; case '@': a = lim(a, 1, w - t->cx); memmove(row + t->cx + a, row + t->cx, (w - t->cx - a) * sizeof(cell)); wipe(t, at, at + a); break; case 'X': wipe(t, at, at + lim(a, 1, w - t->cx)); break;
	case 'r': t->top = lim(a - 1, 0, t->h - 1); t->bot = t->np > 1 && t->p[1] > 0 ? lim(t->p[1] - 1, 0, t->h - 1) : t->h - 1; if (t->top >= t->bot) t->top = 0, t->bot = t->h - 1; t->cx = t->cy = 0; break; case 's': t->sx = t->cx; t->sy = t->cy; break; case 'u': t->cx = t->sx; t->cy = t->sy; break;
	case 'm': sgr(t); break; case 'h': case 'l': if (z == 4) t->insert = c == 'h'; break; case 'c': answer(t, "\033[?6c"); break; case 'n': if (z == 6) { char s[24]; answer(t, fmt(s, "\033[%d;%dR", t->cy + 1, t->cx + 1)); } else if (z == 5) answer(t, "\033[0n"); break; }
}
static void unform(struct vt *t) { giveback(t->form, 4096); t->form = NULL; }
static void lay(struct win *w)	/* a row for each thing, buttons beside each other; the window takes the size of it */
{
	struct form *q = V(w)->form; int i, y = 1, x = 2, wide = 30; struct item *p, *o = NULL; for (i = 0; i < q->n; i++) { const char *s; int n = 2; p = q->i + i; for (s = p->text; *s; s++) n += (*s & 0xc0) != 0x80; if (o && p->kind == 'b' && o->kind == 'b' && x + n < 46) ; else { if (o) y += o->kind == 'l' && p->kind == 'l' ? 1 : 2; x = 2; } p->x = x; p->y = y; p->w = p->kind == 'g' ? 0 : n; x += n + 1; if (x + 1 > wide) wide = x + 1; o = p; }
	if (w->max) { redraw(w); return; } dirty(w->x, w->y, w->w + 2, w->h + 1); w->w = wide; w->h = y + 3 < 6 ? 6 : y + 3; if (w->h > H - 2) w->h = H - 2; if (w->x + w->w > W) w->x = W - w->w; if (w->x < 0) w->x = 0; if (w->y + w->h > H) w->y = H - w->h; dirty(w->x, w->y, w->w + 2, w->h + 1);
}
static void form_osc(struct win *w, char *s)
{
	struct vt *t = V(w); struct form *q; int kind = *s, i; u32 n; char *id, *x; if (kind == 'x') { unform(t); redraw(w); return; } if (!kind || s[1] != ';') return; id = s + 2; if (kind == 'w') { if (!t->form && !(t->form = get(4096))) return; memset(t->form, 0, 4096); retitle(w, id); lay(w); return; }
	if (!(q = t->form) || (kind != 'l' && kind != 'g' && kind != 'b') || !(x = strchr(id, ';'))) return; *x++ = 0; if (!*id || strlen(id) > 15) return; for (i = 0; i < q->n && strcmp(q->i[i].id, id); i++) ; if (i == 40) return; n = strlen(x); if (n > 43) { n = 43; while (n && (x[n] & 0xc0) == 0x80) n--; } x[n] = 0;
	if (i < q->n && q->i[i].kind == kind && !strcmp(q->i[i].text, x)) return; { int same = i < q->n && (kind == 'g' || strlen(q->i[i].text) == n); q->i[i].kind = kind; memcpy(q->i[i].id, id, strlen(id) + 1); memcpy(q->i[i].text, x, n + 1); if (i == q->n) { q->n++; if (kind == 'b' && q->i[q->sel].kind != 'b') q->sel = i; } if (same) redraw(w); else lay(w); }
}
static void press(struct vt *t, int i) { char b[20]; struct form *q = t->form; if (i >= q->n || q->i[i].kind != 'b') return; q->sel = i; fmt(b, "%s\n", q->i[i].id); if (t->fd >= 0) sys(NR_write, t->fd, b, strlen(b)); }
static void fdraw(struct win *w, int x, int y, int cw, int ch)
{
	struct form *q = V(w)->form; int i; fill(x, y, cw, ch, PAGE); for (i = 0; i < q->n; i++) { struct item *p = q->i + i; if (p->y >= ch) break; if (p->kind == 'l') text(x + p->x, y + p->y, p->text, TEXT, PAGE, cw - 4); else if (p->kind == 'b') button(x + p->x, y + p->y, p->text, i == q->sel); else { int v = num(p->text, NULL), l = cw - 9, k; char b[8]; if (v > 100) v = 100; fill(x + 2, y + p->y, l, 1, FIELD); k = v * l * 8 / 100; fill(x + 2, y + p->y, k >> 3, 1, ACCENT); if (k & 7) put(x + 2 + (k >> 3), y + p->y, 0x2590 - (k & 7), ACCENT, FIELD); text(x + cw - 6, y + p->y, fmt(b, "%3d%%", v), DIM, PAGE, 5); } }
}
static void eat(struct win *win, u8 c)
{
	struct vt *t = V(win);
	if (t->state == 5) { if (c == 7 || c == 27 || c == 0x9c) { t->osc[t->nosc] = 0; if (!strncmp(t->osc, "7777;", 5)) form_osc(win, t->osc + 5); else if (t->osc[1] == ';' && (t->osc[0] == '0' || t->osc[0] == '2')) retitle(win, t->osc + 2); t->state = c == 27 ? 6 : 0; } else if (t->nosc < sizeof t->osc - 1) t->osc[t->nosc++] = c; return; } if (t->state == 6) { t->state = 0; return; }
	if (c == 27) { t->state = 1; t->uleft = 0; return; } if (c < 32) { if (c == '\n' || c == 11 || c == 12) t->wrap = 0, newline(t); else if (c == '\r') t->cx = t->wrap = 0; else if (c == 8) { if (t->cx) t->cx -= !t->wrap; t->wrap = 0; } else if (c == 9) { t->cx = (t->cx | 7) + 1; if (t->cx > t->w - 1) t->cx = t->w - 1; } else if (c == 14) t->graph = 1; else if (c == 15) t->graph = 0; return; }
	switch (t->state) {
	case 0: if (c < 128) { t->uleft = 0; if (c != 127) show(t, t->last = c); } else if (c >= 0xc0) t->uleft = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3, t->uc = c & (63 >> t->uleft); else if (t->uleft) { t->uc = t->uc << 6 | (c & 63); if (!--t->uleft) show(t, t->uc); } break;
	case 1: t->state = 0; if (c == '[') t->state = 2, t->np = 0, t->priv = 0, memset(t->p, 0, sizeof t->p); else if (c == ']') t->state = 5, t->nosc = 0; else if (c == '(' || c == ')') t->state = c == '(' ? 3 : 4; else if (c == '7') t->sx = t->cx, t->sy = t->cy, t->sfg = t->fg, t->sbg = t->bg, t->sattr = t->attr; else if (c == '8') t->cx = lim(t->sx, 0, t->w - 1), t->cy = lim(t->sy, 0, t->h - 1), t->fg = t->sfg, t->bg = t->sbg, t->attr = t->sattr; else if (c == 'M') { if (t->cy == t->top) down(t, t->top, 1); else if (t->cy) t->cy--; } else if (c == 'D') newline(t); else if (c == 'E') t->cx = 0, newline(t); else if (c == 'c') { t->fg = DEF_FG; t->bg = DEF_BG; t->attr = t->inv = 0; wipe(t, 0, t->w * t->h); t->cx = t->cy = 0; } break;
	case 3: t->graph = c == '0'; t->state = 0; break; case 4: t->state = 0; break;
	case 2: if (c >= '0' && c <= '9') { if (!t->np) t->np = 1; if (t->p[t->np - 1] < 3000) t->p[t->np - 1] = t->p[t->np - 1] * 10 + c - '0'; } else if (c == ';' || c == ':') { if (!t->np) t->np = 1; if (t->np < NPAR) t->np++; } else if (c >= '<' && c <= '?') t->priv = c; else if (c >= 64) { t->state = 0; csi(t, c); } else if (c < 48) t->priv = c; break;
	}
}
/* ---- the program behind it ---- */
static int pair(char *slave)	/* one free pseudo terminal: its near end */
{
	int i, fd; char m[] = "/dev/ptyp0"; for (i = 0; i < 4; i++) { m[9] = '0' + i; if ((fd = sys(NR_open, m, 2 | 02004000, 0)) >= 0) { memcpy(slave, m, 11); slave[5] = 't'; return fd; } }
#ifdef ONPC	/* the tests on a computer */
	{ int z = 0, k; if ((fd = sys(NR_open, "/dev/ptmx", 2 | 02004000, 0)) < 0) return fd; sys(NR_ioctl, fd, 0x40045431, &z); sys(NR_ioctl, fd, 0x80045430, &k); fmt(slave, "/dev/pts/%d", k); return fd; }
#endif
	return fd;
}
static void measure(struct vt *t) { u16 s[4] = { t->h, t->w, 0, 0 }; if (t->fd >= 0) sys(NR_ioctl, t->fd, 0x5414, s); }
static int begin_(struct vt *t)
{
	char slave[24]; const char *a[4], *e[24]; int i, n = 0, pid; static const char term_[] = "TERM=xterm-256color"; if ((t->fd = pair(slave)) < 0) return -1; measure(t);
	for (i = 0; environ[i] && n < 21; i++) if (strncmp(environ[i], "TERM=", 5) && strncmp(environ[i], "COLORTERM=", 10) && strncmp(environ[i], "DESKTOP", 7)) e[n++] = environ[i]; e[n++] = term_; e[n++] = "DESKTOP=1"; e[n] = NULL; a[0] = t->cmd[0] ? "sh" : "-sh"; a[1] = "-c"; a[2] = t->cmd; a[3] = NULL; if (!t->cmd[0]) a[1] = NULL;
	if (!(pid = vfork())) { int s; sys(NR_setsid); if ((s = sys(NR_open, slave, 2, 0)) < 0) sys(NR_exit, 126); sys(NR_ioctl, s, 0x540e, 0); sys(NR_dup2, s, 0); sys(NR_dup2, s, 1); sys(NR_dup2, s, 2); if (s > 2) sys(NR_close, s); sys(NR_execve, "/bin/sh", a, e); sys(NR_exit, 127); }
	t->pid = pid; return pid < 0 ? -1 : 0;
}
static int topen(struct win *w, const char *arg)
{
	struct vt *t = get(4096); if (!t) return -1; w->data = t; t->fd = -1; t->w = inner_w(w); t->h = inner_h(w); t->bot = t->h - 1; t->fg = DEF_FG; t->bg = DEF_BG; t->bytes = (t->w * t->h * sizeof(cell) + 4095) & ~4095u; if (!(t->g = get(t->bytes))) { giveback(t, 4096); return -1; }
	wipe(t, 0, t->w * t->h); if (arg) { u32 n = strlen(arg); if (n > 79) n = 79; memcpy(t->cmd, arg, n); } if (begin_(t) < 0) { const char *s = t->fd < 0 ? "No terminal is free: four is the limit, or the kernel has none (this needs the desktop image)." : "The shell did not start."; while (*s) eat(w, *s++); t->dead = 1; t->hide = 1; } return 0;
}
int term_fd(struct win *w) { return w->data && !V(w)->dead ? V(w)->fd : -1; }
void term_feed(struct win *w)
{
	struct vt *t = V(w); char b[512]; long r = sys(NR_read, t->fd, b, sizeof b), i; if (r <= 0) { int st; if (r == -4 || r == -11) return; sys(NR_close, t->fd); t->fd = -1; sys(NR_wait4, t->pid, &st, 0, 0); t->dead = 1; i = t->form && !st; unform(t); if ((w->app == APP_WEB || w->app == APP_STORE || w->app == APP_NEWS) || (w->app == APP_TERM && (!t->cmd[0] || i || ends(t->cmd, "; exec sh")))) { shut(w); return; } { const char *s = w->app == APP_CODE ? "\r\n\033[2m[finished: Esc goes back to the text]\033[0m" : "\r\n\033[2m[finished: Enter closes]\033[0m"; while (*s) eat(w, *s++); } t->hide = 1; redraw(w); if (w->app == APP_CODE) code_done(w); return; }
	for (i = 0; i < r; i++) eat(w, b[i]); t->ma = t->mz = 0; redraw(w);
}
static void tresize(struct win *w)
{
	struct vt *t = V(w); int nw = inner_w(w), nh = inner_h(w), y, cut; u32 n = (nw * nh * sizeof(cell) + 4095) & ~4095u; cell *g, *o; if (nw == t->w && nh == t->h) return; if (t->other) other(t, 0); if (!(g = get(n))) return; o = t->g; { cell c = { ' ', DEF_FG, DEF_BG }; for (y = 0; y < nw * nh; y++) g[y] = c; }
	cut = t->cy >= nh ? t->cy - nh + 1 : 0; for (y = 0; y < nh && y + cut < t->h; y++) memcpy(g + y * nw, o + (y + cut) * t->w, (nw < t->w ? nw : t->w) * sizeof(cell)); giveback(o, t->bytes); t->g = g; t->bytes = n; t->w = nw; t->h = nh; t->top = 0; t->bot = nh - 1; t->cy -= cut; t->cx = lim(t->cx, 0, nw - 1); t->wrap = 0; t->ma = t->mz = 0; measure(t);
}
static void tdraw(struct win *w, int x, int y, int cw, int ch)
{
	struct vt *t = V(w); int i, j; tresize(w); if (t->form) { fdraw(w, x, y, cw, ch); return; }
	if (t->back) {	/* the history, in one colour */
		int lines = 0, first, k = 0; const char *p = t->hist, *e = t->hist + t->hn; for (; p < e; p++) lines += *p == '\n'; if (t->back > lines) t->back = lines; first = lines - t->back; for (p = t->hist; k < first && p < e; p++) k += *p == '\n';
		for (j = 0; j < t->h; j++) if (p < e) { char b[260]; int n = 0; while (p < e && *p != '\n') { if (n < 258) b[n++] = *p; p++; } p++; b[n] = 0; fill(x, y + j, t->w, 1, PAGE); text(x, y + j, b, DIM, PAGE, t->w); } else { int r = j - t->back; for (i = 0; i < t->w; i++) { cell *c = t->g + r * t->w + i; put(x + i, y + j, c->ch, c->fg, c->bg); } } return; }
	{ int a = t->ma < t->mz ? t->ma : t->mz, z = t->ma + t->mz - a; for (j = 0; j < t->h; j++) for (i = 0; i < t->w; i++) { int k = j * t->w + i, in = a != z && k >= a && k <= z; cell *c = t->g + k; put(x + i, y + j, c->ch, in ? SELTEXT : c->fg, in ? SELECT : c->bg); } }
	if (focused() == w && !t->hide) curx = x + t->cx, cury = y + t->cy;
}
static void chosen(struct vt *t)	/* what the mouse has marked goes to the clipboard: lines without the blanks at their ends */
{
	int a = t->ma < t->mz ? t->ma : t->mz, z = t->ma + t->mz - a, i, e; u32 n = 0, room = (z - a + 1) * 3 + t->h + 1; char *b = get(room); if (!b) return;
	while (a <= z) { e = a - a % t->w + t->w - 1; if (e > z) e = z; for (i = e; i >= a && CHAR(t->g[i].ch) == ' '; i--) ; for (; a <= i; a++) { u32 c = CHAR(t->g[a].ch); if (c < 128) b[n++] = c; else if (c < 2048) b[n++] = 192 | c >> 6, b[n++] = 128 | (c & 63); else b[n++] = 224 | c >> 12, b[n++] = 128 | (c >> 6 & 63), b[n++] = 128 | (c & 63); } a = e + 1; if (a <= z) b[n++] = '\n'; }
	if (n) clip_put(b, n), say("Copied. Ctrl-V puts it into a text, Ctrl-] v into a terminal."); giveback(b, room);
}
static void paste(struct vt *t)
{ const char *b; u32 n = clip_get(&b), i = 0, tries = 0; char c; if (!n) { say("Nothing was copied yet."); return; } while (i < n && t->fd >= 0 && !t->form && tries < 100) { c = b[i] == '\n' ? '\r' : b[i]; if (sys(NR_write, t->fd, &c, 1) == 1) i++, tries = 0; else nap(5), tries++; } }
static void tkey(struct win *w, int k)
{
	struct vt *t = V(w); char b[12]; int n = 0, base = k & 0x1ffff; if (t->ma != t->mz) t->ma = t->mz = 0, redraw(w); if (k == (K_INS | K_SHIFT)) { if (!t->dead) t->back = 0, paste(t); return; } if (k & K_SHIFT && (base == K_PGUP || base == K_PGDN) && !t->form && !t->other) { t->back += base == K_PGUP ? t->h - 1 : 1 - t->h; if (t->back < 0) t->back = 0; redraw(w); return; } if (t->dead) { if (base == '\r' || base == 'q' || base == 27) shut(w); return; } if (t->form && k != 3) { struct form *q = t->form; int i = q->sel, d = k == 9 || k == K_RIGHT || k == K_DOWN ? 1 : k == K_BTAB || k == K_LEFT || k == K_UP ? -1 : 0; if (k == '\r' || k == ' ') press(t, i); if (d) while ((i += d) >= 0 && i < q->n) if (q->i[i].kind == 'b') { q->sel = i; break; } redraw(w); return; } if (t->back) { t->back = 0; redraw(w); }
	if (base >= 0x10000) { static const char s[] = "ABCDHF56238"; int i = base - K_UP; if (i < 6) { b[n++] = 27; if (k & 0xe0000) { b[n++] = '['; b[n++] = '1'; b[n++] = ';'; b[n++] = '1' + !!(k & K_SHIFT) + 2 * !!(k & K_ALT) + 4 * !!(k & K_CTRL); } else b[n++] = t->app ? 'O' : '['; b[n++] = s[i]; } else if (i < 10) b[n++] = 27, b[n++] = '[', b[n++] = i == 6 ? '5' : i == 7 ? '6' : i == 8 ? '2' : '3', b[n++] = '~'; else if (base == K_BTAB) b[n++] = 27, b[n++] = '[', b[n++] = 'Z'; else return; }
	else { if (k & K_ALT) b[n++] = 27; if (base < 128) b[n++] = base; else if (base < 2048) b[n++] = 192 | base >> 6, b[n++] = 128 | (base & 63); else b[n++] = 224 | base >> 12, b[n++] = 128 | (base >> 6 & 63), b[n++] = 128 | (base & 63); }
	sys(NR_write, t->fd, b, n);
}
static void tmouse(struct win *w, int what, int x, int y)
{ struct vt *t = V(w); if (t->mouse && !t->form && !t->dead && !t->back) { char b[24]; if (what == MOVE) return; answer(t, fmt(b, "\033[<%d;%d;%d%c", what == WHEELUP ? 64 : what == WHEELDOWN ? 65 : 0, x + 1, y + 1, what == UP ? 'm' : 'M')); return; }	/* the program wants to hear of it */
  if (t->form) { int i; if (what == DOWN || what == TWICE) for (i = 0; i < t->form->n; i++) { struct item *p = t->form->i + i; if (p->kind == 'b' && y == p->y && x >= p->x && x < p->x + p->w) { press(t, i); redraw(w); break; } } return; } if (what != WHEELUP && what != WHEELDOWN) { int at = lim(y, 0, t->h - 1) * t->w + lim(x, 0, t->w - 1), a = at, z = at; if (t->back) return; if (what == DOWN) t->ma = t->mz = at; else if (what == MOVE) t->mz = at; else if (what == TWICE) { while (a % t->w && CHAR(t->g[a - 1].ch) > ' ') a--; while ((z + 1) % t->w && CHAR(t->g[z + 1].ch) > ' ') z++; if (CHAR(t->g[at].ch) != ' ') t->ma = a, t->mz = z; } else if (what == UP) { if (t->ma != t->mz) chosen(t); } redraw(w); return; } t->ma = t->mz = 0; if (t->other) { int i; for (i = 0; i < 3; i++) tkey(w, what == WHEELUP ? K_UP : K_DOWN); return; } t->back += what == WHEELUP ? 3 : -3; if (t->back < 0) t->back = 0; redraw(w); }
static void tclose(struct win *w) { struct vt *t = V(w); int st, i; if (t->fd >= 0) { sys(NR_close, t->fd); sys(NR_kill, -t->pid, 1); for (i = 0; i < 20 && sys(NR_wait4, t->pid, &st, 1, 0) == 0; i++) nap(10); if (i == 20) sys(NR_kill, -t->pid, 9), sys(NR_wait4, t->pid, &st, 0, 0); } unform(t); giveback(t->other, t->bytes); giveback(t->g, t->bytes); giveback(t, 4096); }
int term_dead(struct win *w) { return V(w)->dead; }
static int about(const char *b, const char *file, char *msg, int max) { u32 n = strlen(file); const char *p; int l; for (p = b; (p = strstr(p, file)); p++) if ((p == b || p[-1] == '/' || p[-1] == ' ') && p[n] == ':' && p[n + 1] >= '0' && p[n + 1] <= '9') { l = num(p + n + 1, &p); while (*p == ':' || *p == ' ' || (*p >= '0' && *p <= '9')) p++; while (*p && *p != '\n' && --max > 0) *msg++ = *p++; *msg = 0; return l; } return 0; }
int term_find(struct win *w, const char *file, char *msg, int max)
{
	struct vt *t = V(w); char b[260]; int i, j, l; const char *p = t->hist, *e = p + t->hn; while (p < e) { for (i = 0; p < e && *p != '\n'; p++) if (i < 259) b[i++] = *p; p++; b[i] = 0; if ((l = about(b, file, msg, max))) return l; }
	for (j = 0; j < t->h; j++) { for (i = 0; i < t->w && i < 259; i++) { u32 c = CHAR(t->g[j * t->w + i].ch); b[i] = c < 128 ? c : '?'; } while (i && b[i - 1] == ' ') i--; b[i] = 0; if ((l = about(b, file, msg, max))) return l; } return 0;
}
static int wopen(struct win *w, const char *arg) { char c[80] = "weblyne"; if (arg && strlen(arg) < 68 && !strchr(arg, '\'')) { u32 n = strlen(arg); memcpy(c + 7, " '", 2); memcpy(c + 9, arg, n); memcpy(c + 9 + n, "'", 2); } return topen(w, c); }	/* the browser is a program of its own, in a window like any other */
const struct app app_web = { "WebLyne", 86, 24, wopen, tdraw, tkey, tmouse, NULL, tclose };
static int sopen(struct win *w, const char *arg) { (void)arg; return topen(w, "store"); }	/* and so is the store */
static int nopen(struct win *w, const char *arg) { (void)arg; return topen(w, "news all | less"); }
const struct app app_news = { "News", 84, 24, nopen, tdraw, tkey, tmouse, NULL, tclose };
const struct app app_store = { "Store", 92, 26, sopen, tdraw, tkey, tmouse, NULL, tclose };
const struct app app_term = { "Terminal", 72, 21, topen, tdraw, tkey, tmouse, NULL, tclose };
struct win *term_run(const char *cmd, const char *title) { struct win *w = launch(APP_TERM, cmd); if (w && title) retitle(w, title); return w; }
