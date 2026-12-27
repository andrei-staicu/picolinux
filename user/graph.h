/* Numbers that come in lines, kept for a picture of the last ones. Used by plot.c and by the Plot window of the desktop.
 * A line may hold up to three; what stands around them ("27.1 C", "x=3, y=4") does not matter. */
#define GN 300
#define NONE ((int)0x80000000)
struct graph { int v[3][GN]; int n, ns, unit, ll; u32 total; char line[80]; };	/* unit: 1000 for thousandths, 1 when the numbers are too large for that */
static void g_start(struct graph *g) { memset(g, 0, sizeof *g); g->unit = 1000; }
static int g_num(const char **p, int *big)	/* thousandths; *big when it does not fit */
{
	const char *s = *p; int neg = *s == '-'; u32 v = 0, d = 0, k = 100; s += neg || *s == '+'; *big = 0;
	while (*s >= '0' && *s <= '9') { if (v < 200000000) v = v * 10 + *s - '0'; s++; } if (*s == '.') for (s++; *s >= '0' && *s <= '9'; s++) d += (*s - '0') * k, k /= 10;
	*p = s; if (v >= 2000000) { *big = 1; return neg ? -(int)v : (int)v; } v = v * 1000 + d; return neg ? -(int)v : (int)v;
}
static void g_add(struct graph *g, const int *x, int k)
{
	int i; if (g->n == GN) { for (i = 0; i < 3; i++) memmove(g->v[i], g->v[i] + 1, (GN - 1) * 4); g->n--; }
	for (i = 0; i < 3; i++) g->v[i][g->n] = i < k ? x[i] : NONE; if (k > g->ns) g->ns = k; g->n++; g->total++;
}
static int g_line(struct graph *g, const char *s)	/* 1: there was a number in it */
{
	int x[3], b[3], k = 0, i, j; char before = ' ';
	while (*s && k < 3) { if (((*s >= '0' && *s <= '9') || ((*s == '-' || *s == '+' || *s == '.') && s[1] >= '0' && s[1] <= '9')) && strchr(" \t,;:=([", before)) { x[k] = g_num(&s, &b[k]); k++; before = 'x'; } else before = *s++; }
	if (!k) return 0; for (i = 0; i < k; i++) if (b[i] && g->unit > 1) { for (j = 0; j < 3; j++) { int m; for (m = 0; m < g->n; m++) if (g->v[j][m] != NONE) g->v[j][m] /= 1000; } g->unit = 1; }
	if (g->unit == 1) for (i = 0; i < k; i++) if (!b[i]) x[i] /= 1000; g_add(g, x, k); return 1;
}
static int g_feed(struct graph *g, const char *s, u32 n)	/* any piece of text; how many lines had numbers */
{
	int got = 0; for (; n--; s++) if (*s == '\n' || *s == '\r') { g->line[g->ll] = 0; if (g->ll) got += g_line(g, g->line); g->ll = 0; } else if (g->ll < (int)sizeof g->line - 1) g->line[g->ll++] = *s; return got;
}
static int g_step(struct graph *g, int seen, int *lo, int *hi)	/* round ends for the last `seen`; returns the distance of the marks */
{
	int i, j, a = 0x7fffffff, b = -0x7fffffff, st = 1; for (j = 0; j < 3; j++) for (i = g->n > seen ? g->n - seen : 0; i < g->n; i++) { int v = g->v[j][i]; if (v == NONE) continue; if (v < a) a = v; if (v > b) b = v; }
	if (a > b) a = 0, b = g->unit; if (a == b) a -= g->unit / 10 + 1, b += g->unit / 10 + 1;
	{ u32 d = (u32)b - (u32)a; while (d / st > 5) st = d / st / 2 <= 5 ? st * 2 : d / st / 5 <= 5 ? st * 5 : st * 10; }
	{ s64 x = a, y = b; x = a >= 0 ? a / st : -((-(s64)a + st - 1) / st); y = b >= 0 ? ((s64)b + st - 1) / st : -(-(s64)b / st); if (x * st < -2000000000 || y * st > 2000000000) *lo = a, *hi = b; else *lo = x * st, *hi = y * st; } return st;
}
/* The picture has 2 columns and 4 rows of dots in each character. These are the dots of character x, y (from the top) of w by h for one series: a braille pattern */
static int g_dots(struct graph *g, int s, int x, int y, int w, int h, int lo, int hi)
{
	int c, bits = 0; for (c = 0; c < 2; c++) {
		int i = g->n - 2 * w + 2 * x + c, a, b, t, r; if (i < 0 || g->v[s][i] == NONE) continue; b = (int)(((s64)g->v[s][i] - lo) * (4 * h - 1) / ((s64)hi - lo)); a = i && g->v[s][i - 1] != NONE ? (int)(((s64)g->v[s][i - 1] - lo) * (4 * h - 1) / ((s64)hi - lo)) : b;
		if (a > b) a--, t = a, a = b, b = t; else if (a < b) a++; for (r = 0; r < 4; r++) { t = 4 * h - 1 - (4 * y + r); if (t >= a && t <= b) bits |= r < 3 ? 1 << (r + 3 * c) : 64 << c; } } return bits;
}
static char *g_text(char *b, int v, int unit)	/* 27.1, as short as it is exact */
{
	char d[16]; int k = 0, n = 0, dec = 0; u32 u = v < 0 ? -(u32)v : (u32)v, f = u % unit; if (v < 0) b[n++] = '-'; u /= unit; do d[k++] = '0' + u % 10; while (u /= 10); while (k) b[n++] = d[--k];
	if (f) { b[n++] = '.'; for (dec = 100; f; dec /= 10) b[n++] = '0' + f / dec, f %= dec; } b[n] = 0; return b;
}
