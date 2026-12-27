/* The Plot window: the chip's temperature, free memory or an analog pin once a second, or the numbers a command prints. Included by apps.c. */
#include "../graph.h"
struct plotw { struct graph g; int src, fd, pid, hold; u8 asking; char cmd[80], ask[80]; };
_Static_assert(sizeof(struct plotw) <= 4096, "one page");
#define G(w) ((struct plotw *)(w)->data)
static const char *const psrc[] = { "Temperature", "Memory", "GP26", "GP27", "GP28", "Command" };
static void gstop(struct plotw *t) { int st, i; if (t->fd < 0) return; sys(NR_close, t->fd); t->fd = -1; sys(NR_kill, -t->pid, 1); for (i = 0; i < 20 && sys(NR_wait4, t->pid, &st, 1, 0) == 0; i++) nap(10); if (i == 20) sys(NR_kill, -t->pid, 9), sys(NR_wait4, t->pid, &st, 0, 0); }
static void grun(struct win *w)	/* what it prints comes through a pipe */
{
	struct plotw *t = G(w); int p[2], pid; const char *a[4] = { "sh", "-c", t->cmd, NULL }; gstop(t); g_start(&t->g); t->src = 5; t->hold = 0; retitle(w, t->cmd); redraw(w); if (sys(NR_pipe2, p, 02000000) < 0) return;
	if (!(pid = vfork())) { int n = sys(NR_open, "/dev/null", 0, 0); sys(NR_setsid); if (n >= 0) sys(NR_dup2, n, 0); sys(NR_dup2, p[1], 1); sys(NR_dup2, p[1], 2); sys(NR_execve, "/bin/sh", a, environ); sys(NR_exit, 127); }
	sys(NR_close, p[1]); if (pid < 0) { sys(NR_close, p[0]); say("Not enough memory."); return; } t->fd = p[0]; t->pid = pid;
}
int plot_fd(struct win *w) { return G(w)->fd; }
void plot_feed(struct win *w)
{ struct plotw *t = G(w); char b[512]; int st; long r = sys(NR_read, t->fd, b, sizeof b); if (r == -4 || r == -11) return; if (r <= 0) { g_feed(&t->g, "\n", 1); sys(NR_close, t->fd); t->fd = -1; sys(NR_kill, -t->pid, 1); sys(NR_wait4, t->pid, &st, 0, 0); redraw(w); return; } if (g_feed(&t->g, b, r) && !t->hold) redraw(w); }
static void gtick(struct win *w)
{
	struct plotw *t = G(w); int v; if (t->src > 4 || t->hold) return; v = t->src == 0 ? centidegrees() * 10 : t->src == 1 ? (f.total - f.mem) * 1000 : volts(t->src + 24); if (t->src == 1 && f.total > 99999) v = (f.total - f.mem) >> 10, v *= 1000; g_add(&t->g, &v, 1); redraw(w);
}
static void gpick(struct win *w, int s) { struct plotw *t = G(w); if (s == 5) { t->asking = 1; memcpy(t->ask, t->cmd, 80); redraw(w); return; } gstop(t); g_start(&t->g); t->src = s; t->hold = 0; retitle(w, "Plot"); gtick(w); redraw(w); }
static int gopen(struct win *w, const char *a) { if (!(w->data = get(4096))) return -1; G(w)->fd = -1; if (a) plot_run(w, a); else gpick(w, 0); return 0; }
void plot_run(struct win *w, const char *cmd) { if (strlen(cmd) < 80) { memcpy(G(w)->cmd, cmd, strlen(cmd) + 1); G(w)->asking = 0; grun(w); } }
static void gdraw(struct win *w, int x, int y, int cw, int ch)
{
	static const u8 cl[] = { ACCENT, LEAF, AMBER }; struct plotw *t = G(w); struct graph *g = &t->g; int i, j, s, lo, hi, st, X = x + 9, gw = cw - 10, gh = ch - 4 - (g->ns > 1 ? g->ns : 1), row = 0; char b[110], m[20], c[20]; back(x, y, cw, ch); if (gw > GN / 2) gw = GN / 2; if (gh < 2) gh = 2;
	fill(x, y, cw, 1, SIDE); for (i = x + 1, j = 0; j < 6 && i + (int)strlen(psrc[j]) + 2 < x + cw; j++) i += btn(1 + j, i, y, psrc[j], j == t->src); if (i + 7 < x + cw) btn(7, x + cw - 7, y, t->hold ? " Go " : "Hold", t->hold);
	if (t->asking) { i = x + 1 + text(x + 1, y + 1, "Command ", TEXT | B, -1, 9); fill(i, y + 1, x + cw - i - 1, 1, FIELD); s = strlen(t->ask); j = x + cw - i - 4; i += 1 + text(i + 1, y + 1, s > j ? t->ask + s - j : t->ask, TEXT, FIELD, j); if (focused() == w) curx = i, cury = y + 1; }
	else text(x + 1, y + 1, t->src == 5 ? fmt(b, "%s%s", t->cmd, t->fd < 0 ? "  (ended)" : "") : t->src == 0 ? "the chip, in \xc2\xb0""C, once a second" : t->src == 1 ? "free memory, once a second" : "volts, once a second", DIM, -1, cw - 2);
	st = g_step(g, 2 * gw, &lo, &hi);
	for (j = 0; j < gh; j++) {	/* a mark stands in the row where its value is */
		int top = 4 * gh - 1 - 4 * j, k; const char *l = ""; s64 v; for (v = lo; v <= hi; v += st) { k = (int)((v - lo) * (4 * gh - 1) / ((s64)hi - lo)); if (k <= top && k > top - 4 && (!*l || j < gh - 1)) l = g_text(b, (int)v, g->unit); } row = y + 2 + j; if (*l) text(X - 1 - strlen(l), row, l, DIM, -1, 8);
		for (i = 0; i < gw; i++) { int d = 0, who = 0; for (s = 0; s < g->ns; s++) if ((k = g_dots(g, s, i, j, gw, gh, lo, hi))) d |= k, who = s; put(X + i, row, d ? 0x2800 + d : *l ? 0x2500 : ' ', d ? cl[who] : FIELD, -1); } }
	row += 2; for (s = 0; s < g->ns; s++) { int a = 0x7fffffff, z = -0x7fffffff, k = 0, at = 0; s64 sum = 0; for (i = g->n > 2 * gw ? g->n - 2 * gw : 0; i < g->n; i++) { int v = g->v[s][i]; if (v == NONE) continue; if (v < a) a = v; if (v > z) z = v; sum += v; k++; at = v; } if (!k) continue; put(x + 2, row, 0x25cf, cl[s], -1); i = x + 4 + text(x + 4, row, g_text(b, at, g->unit), TEXT | B, -1, 12); g_text(m, a, g->unit); g_text(c, z, g->unit); { char q[20]; g_text(q, (int)(sum / k), g->unit); fmt(b, "from %s to %s, mean %s, %d numbers", m, c, q, k); } text(i + 3, row++, b, DIM, -1, x + cw - i - 4); }
	if (!g->total) text(X, y + 3, t->src < 5 || t->fd >= 0 ? "Waiting for the first number .." : "It printed no numbers. Its last words:", DIM, -1, gw); if (!g->total && t->src == 5 && t->fd < 0) text(X, y + 4, g->line, TEXT, -1, gw);
}
static void gsave(struct win *w)	/* the numbers as text, one line each */
{
	struct graph *g = &G(w)->g; char p[32], *b = get(12288), q[20]; u32 n = 0; int i, s; struct stat64 st; if (!b) return; for (i = 0; i < g->n; i++) { for (s = 0; s < g->ns; s++) if (g->v[s][i] != NONE) { g_text(q, g->v[s][i], g->unit); if (n + strlen(q) + 2 > 12288) break; if (s) b[n++] = ','; memcpy(b + n, q, strlen(q)); n += strlen(q); } if (n < 12288) b[n++] = '\n'; }
	for (i = 1; i < 100 && sys(NR_stat64, fmt(p, "/root/plot-%d.csv", i), &st) >= 0; i++) ; i = put_file(p, b, n); giveback(b, 12288); { char m[60]; say(i < 0 ? "It cannot be written." : fmt(m, "Saved as %s.", p)); }
}
static void gkey(struct win *w, int k)
{
	struct plotw *t = G(w); u32 n = strlen(t->ask); if (t->asking) { if (k == 27) t->asking = 0; else if (k == '\r') { t->asking = 0; if (n) { memcpy(t->cmd, t->ask, 80); grun(w); } } else if ((k == 127 || k == 8) && n) t->ask[n - 1] = 0; else if (k == 21) t->ask[0] = 0; else if (k >= 32 && k < 127 && n < 78) t->ask[n] = k, t->ask[n + 1] = 0; redraw(w); return; }
	if (k == K_RIGHT || k == 9) gpick(w, (t->src + 1) % 5); else if (k == K_LEFT) gpick(w, t->src ? (t->src - 1) % 5 : 4); else if (k == 'c' || k == '\r') gpick(w, 5); else if (k == ' ' || k == 'h') t->hold = !t->hold, redraw(w); else if (k == 's') gsave(w); else nokey(w, k);
}
static void gmouse(struct win *w, int what, int x, int y) { int h; if (what != DOWN || !(h = probe(w, x, y))) return; if (h == 7) G(w)->hold = !G(w)->hold, redraw(w); else G(w)->asking = 0, gpick(w, h - 1); }
static void gclose(struct win *w) { gstop(G(w)); one_page(w); }
const struct app app_plot = { "Plot", 76, 20, gopen, gdraw, gkey, gmouse, gtick, gclose };
