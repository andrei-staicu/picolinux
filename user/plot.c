/* plot: draws the numbers it reads, while they come: `while true; do temp; sleep 1; done | plot`. Included by tools.c. */
#include "graph.h"
static void plot_draw(struct graph *g, int w, int h, int tty, const char *title)
{
	static const char *const col[] = { "\033[38;5;204m", "\033[38;5;114m", "\033[38;5;214m" }; int lo, hi, st = g_step(g, 2 * w, &lo, &hi), x, y, s, at = 0; char b[20], m[20], c[20];
	if (title) pf(tty ? "%8s \033[1m%s\033[0m\033[K\n" : "%8s %s\n", "", title);
	for (y = 0; y < h; y++) {	/* a mark stands in the row where its value is */
		int top = 4 * h - 1 - 4 * y, k, now = -1; const char *l = ""; s64 v; for (v = lo; v <= hi; v += st) { k = (int)((v - lo) * (4 * h - 1) / ((s64)hi - lo)); if (k <= top && k > top - 4 && (!*l || y < h - 1)) l = g_text(b, (int)v, g->unit); }
		if (tty) ps("\033[90m"); pf("%8s %s", l, *l ? "\xe2\x94\xa4" : "\xe2\x94\x82"); if (tty) ps("\033[0m");
		for (x = 0; x < w; x++) { int d = 0, who = 0; for (s = 0; s < g->ns; s++) { k = g_dots(g, s, x, y, w, h, lo, hi); if (k) d |= k, who = s; } if (!d) { pc(' '); continue; } if (tty && who != now) ps(col[now = who]); pc(0xe2); pc(0xa0 | d >> 6); pc(0x80 | (d & 63)); }
		ps(tty ? "\033[0m\033[K\n" : "\n");
	}
	for (s = 0; s < g->ns; s++) {
		int i, a = 0x7fffffff, z = -0x7fffffff, k = 0; s64 sum = 0; for (i = g->n > 2 * w ? g->n - 2 * w : 0; i < g->n; i++) { int v = g->v[s][i]; if (v == NONE) continue; if (v < a) a = v; if (v > z) z = v; sum += v; k++; at = v; } if (!k) continue;
		if (tty) ps(col[s]); pf("%8s", g_text(b, at, g->unit)); if (tty) ps("\033[0m"); pf("   from %s to %s", g_text(m, a, g->unit), g_text(c, z, g->unit)); pf(", mean %s, %d numbers", g_text(m, (int)(sum / k), g->unit), k); ps(tty ? "\033[K\n" : "\n");
	}
	flush();
}
int plot_main(int c, char **v)	/* plot [-h ROWS] [-t TITLE] [FILE] */
{
	const char *a[2] = { NULL, NULL }; struct { int fd; short want, got; } p = { 0, 1, 0 }; struct graph *g; u16 ws[4] = { 0 }; int tty = term(1, NULL), w = 68, h = 12, rows = 0, end = 0, fresh = 0; long r; u32 last = 0; struct ts t;
	opts(&c, &v, "h:t:", a); if (c > 1) return usage(); if (c && strcmp(v[0], "-") && (p.fd = sys(NR_open, v[0], 0, 0)) < 0) return fail(v[0], p.fd); if (!c && term(0, NULL)) return usage();
	if (tty && sys(NR_ioctl, 1, 0x5413, ws) >= 0) { if (ws[1] > 24) w = ws[1] - 11; if (ws[0] && ws[0] < h + 5) h = ws[0] - 5; } if (a[0]) h = num(a[0], NULL); if (w > GN / 2) w = GN / 2; if (h < 2) h = 2; if (h > 60) h = 60;
	if (BADPTR(g = (struct graph *)sys(NR_mmap2, 0, (sizeof *g + 4095) & ~4095u, 3, 0x22, -1, 0))) return fail("plot", 12); g_start(g);
	while (!end) {
		u32 now; if (sys(NR_poll, &p, 1, fresh ? 100 : -1) > 0) { r = sys(NR_read, p.fd, scratch, 512); if (r <= 0) { end = 1; g_feed(g, "\n", 1); } else fresh += g_feed(g, scratch, r); }
		sys(NR_clock_gettime, 1, &t); now = (u32)t.s * 1000 + (u32)t.ns / 1000000; if (g->total && (end || (tty && fresh && now - last > 200))) { if (rows) pf("\033[%dA", rows); plot_draw(g, w, h, tty, a[1]); rows = h + g->ns + !!a[1]; last = now; fresh = 0; }
	}
	return g->total ? 0 : bad("there were no numbers");
}
