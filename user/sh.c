/* PicoLinux shell. No fork() without an MMU, so programs run through vfork+exec, a sub-shell is
 * `sh -c TEXT`, and loops and conditions are interpreted by walking over the source text again. */
#include "pico.h"
#define NARG 64
#define NENV 24
#define LINE 896u
#define line scratch			/* the line being typed */
#define arena (scratch + LINE)		/* words of the command being run */
#define ARENA (sizeof scratch - LINE)
#define PAGE 4096u
char scratch[1920];
static struct termios cooked;
static char envbuf[512], *env_[NENV + 1];
static const char *p;			/* parse position */
static int status, lastbg, npos; static char **pos;	/* $? $! $0.. */
static u8 cmode, intr, interactive, tty, exiting, brk, cont, ret, opt_e, opt_x, incond;
static u8 more;				/* the input ended inside a construct */
static char *low;			/* the stack must not grow below this */
static char *funcs; static u32 nfuncs;	/* a page of name\0 body\0 pairs, once there is a function */
static char *hist; static u32 nhist; static u8 histnew;	/* a page of lines, oldest first; interactive shells only */
static const char *hd_nl, *hd_end;	/* the end of a line with <<END, and where the text after it ends */
#define STOP (intr | exiting | brk | ret)

static int list(int run, const char *const *stop); static int block(int run); static int compound(int run); static int source(const char *f);
static char *page(void) { char *b = (char *)sys(NR_mmap2, 0, PAGE, 3, 0x22, -1, 0); return BADPTR(b) ? NULL : b; }
/* trap: a page with 256 bytes of text for each signal up to 15; the first one, 0, is for the end of the shell */
static char *traps; static u16 trapped, caught, deaf;	/* those that have a text, those that came and wait for it, those that are ignored */
static u32 listens(void) { return ((interactive ? 6 : trapped & 1 ? 0x4003 : 0) & ~((u32)deaf >> 1)) | (trapped & ~1u) >> 1; }	/* the signals that are held back */
static void hear(int s) { if (trapped >> s & 1) caught |= 1 << s; else if (interactive) intr = 1, status = 130; else exiting = 1, status = 128 + s; }
static int pending(void)		/* Ctrl-C and others, which are held back while the shell itself is at work */
{ u32 set[2] = { listens(), 0 }; struct ts z = { 0, 0 }; int s; if (set[0]) while ((s = sys(NR_sigtimedwait, set, 0, &z, 8)) > 0) hear(s); return intr; }
/* ---- variables (all exported) ---- */
static char **sofar; static int nsofar;	/* A=1 B=$A: the first one counts already */
static char *getvar(const char *n, u32 l)
{ int i; for (i = nsofar; i--; ) if (!strncmp(sofar[i], n, l) && sofar[i][l] == '=') return sofar[i] + l + 1; for (i = 0; env_[i]; i++) if (*env_[i] == *n && !strncmp(env_[i], n, l) && env_[i][l] == '=') return env_[i] + l + 1; return NULL; }
static void setvar(const char *kv)	/* NAME=VALUE, or NAME to remove it; the buffer is packed again */
{
	char *eq = strchr(kv, '='), *q = envbuf; u32 l = eq ? eq - kv : strlen(kv); int i, n = 0;
	for (i = 0; eq && env_[i]; i++) if (*env_[i] == *kv && !strncmp(env_[i], kv, l + 1)) { if (strlen(env_[i]) != strlen(kv)) break; memmove(env_[i], kv, strlen(kv) + 1); return; }	/* as long as the old one: a counter, mostly */
	for (i = 0; env_[i]; i++) {
		u32 len = strlen(env_[i]) + 1; char *e = env_[i];
		if (!strncmp(e, kv, l) && e[l] == '=') continue;
		memmove(q, e, len); env_[n++] = q; q += len;
	}
	if (eq) {
		u32 len = strlen(kv) + 1;
		if (n < NENV && q + len <= envbuf + sizeof envbuf) { memcpy(q, kv, len); env_[n++] = q; }
		else bad("no room for more variables"), status = 1;
	}
	env_[n] = NULL; environ = env_;
}
static int isalpha_(int c) { return ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '_'; }
static int isname(int c) { return isalpha_(c) || (c >= '0' && c <= '9'); }
static int isassign(const char *w) { if (!isalpha_(*w)) return 0; while (isname(*w)) w++; return *w == '='; }

/* ---- words ----
 * Special bytes in a word: \1 \2 \3 an unquoted * ? [, \4 not an item of a for list, \5 between the items of "$@" */
static char *ap, *aend;			/* where words are built */
static u8 over;				/* something did not fit */
static u8 split, skip, dry, many, glob;	/* a value has blanks; do not run $(..); only parsing; "$@" was here; * ? [ were here */
static void put(int c) { if (ap < aend - 1) *ap++ = c; else over = 1; }
static void puts_(const char *s, int q) { for (; s && *s; s++) { put(*s); if (!q && (*s == ' ' || *s == '\n' || *s == '\t')) split = 1; } }
static void putn(int v) { char b[12], *q = b + 11; u32 n = v < 0 ? -v : v; *q = 0; do *--q = '0' + n % 10; while (n /= 10); if (v < 0) put('-'); puts_(q, 1); }
static void subst(int end); static void dollar(int q);
/* ---- $((..)): what C has, on 32-bit integers ---- */
static const char *ex;
static void exsp(void) { while (*ex == ' ' || *ex == '\t' || *ex == '\n') ex++; }
static int expr(int min);
static int assign(const char *n, u32 l, int v)
{ char b[48], *q = b + 47; u32 x = v < 0 ? -v : v; if (l > 30) return v; *q = 0; do *--q = '0' + x % 10; while (x /= 10); if (v < 0) *--q = '-'; *--q = '='; q -= l; memcpy(q, n, l); setvar(q); return v; }
static int prim(void)
{
	int v = 0; const char *n; u32 l; exsp();
	if (*ex == '(') { ex++; v = expr(0); exsp(); if (*ex == ')') ex++; else intr = 1; return v; }
	if ((ex[0] == '-' || ex[0] == '+') && ex[1] != ex[0]) return *ex++ == '-' ? -prim() : prim();
	if (*ex == '!') return ex++, !prim();
	if (*ex == '~') return ex++, ~prim();
	if (*ex >= '0' && *ex <= '9') return num(ex, &ex);
	if (ex[0] == ex[1] && (*ex == '+' || *ex == '-')) { int d = *ex == '+' ? 1 : -1; ex += 2; exsp(); for (n = ex; isname(*ex); ex++) ; l = ex - n; { char *s = getvar(n, l); v = s ? *s == '-' ? -(int)num(s + 1, NULL) : (int)num(s, NULL) : 0; } return assign(n, l, v + d); }
	if (!isalpha_(*ex)) { intr = 1; return 0; }
	for (n = ex; isname(*ex); ex++) ;
	l = ex - n; { char *s = getvar(n, l); v = s ? *s == '-' ? -(int)num(s + 1, NULL) : (int)num(s, NULL) : 0; }
	exsp();
	if (*ex == '=' && ex[1] != '=') { ex++; return assign(n, l, expr(0)); }
	if (ex[0] == ex[1] && (*ex == '+' || *ex == '-')) { assign(n, l, v + (*ex == '+' ? 1 : -1)); ex += 2; return v; }
	if (ex[1] == '=' && *ex && strchr("+-*/%", *ex)) { int op = *ex, r; ex += 2; r = expr(0); if (!r && (op == '/' || op == '%')) { intr = 1; return 0; } return assign(n, l, op == '+' ? v + r : op == '-' ? v - r : op == '*' ? v * r : op == '/' ? v / r : v % r); }
	return v;
}
static int expr(int min)
{
	static const char ops[] = "||\1&&\2==\6!=\6<=\7>=\7<<\10>>\10**\13|\0\3^\0\4&\0\5<\0\7>\0\7+\0\11-\0\11*\0\12/\0\12%\0\12"; int v = prim(), r, i;
	for (;;) {
		exsp();
		for (i = 0; i < (int)sizeof ops - 1; i += 3) if (ex[0] == ops[i] && (!ops[i + 1] || ex[1] == ops[i + 1])) break;
		if (i >= (int)sizeof ops - 1) break;
		if (ops[i + 2] <= min) return v;
		ex += ops[i + 1] ? 2 : 1; r = expr(ops[i + 2] - (i == 24));
		switch (i / 3) {
		case 0: v = v || r; break; case 1: v = v && r; break; case 2: v = v == r; break; case 3: v = v != r; break;
		case 4: v = v <= r; break; case 5: v = v >= r; break; case 6: v <<= r; break; case 7: v >>= r; break;
		case 8: { int b = v; for (v = 1; r > 0; r--) v *= b; break; }
		case 9: v |= r; break; case 10: v ^= r; break; case 11: v &= r; break; case 12: v = v < r; break; case 13: v = v > r; break;
		case 14: v += r; break; case 15: v -= r; break; case 16: v *= r; break;
		default: if (!r) { bad("division by zero"); intr = 1; return 0; } v = ops[i] == '/' ? v / r : v % r;
		}
	}
	if (!min && *ex == '?') { int a, b; ex++; a = expr(0); exsp(); if (*ex == ':') ex++; else intr = 1; b = expr(0); return v ? a : b; }
	return v;
}
static char *formula(int end)		/* the text up to `end`, with the values of $X */
{
	char *mark = ap; int depth = 0;
	while (*p) {
		if (*p == end && !depth) break;
		if (*p == '(') depth++;
		if (*p == ')') depth--;
		if (*p == '$') dollar(1); else put(*p++);
	}
	return mark;
}
static void arith(void)			/* p is at the second parenthesis */
{
	char *mark; int v; p++; mark = formula(')');
	if (*p != ')' || p[1] != ')') { if (!*p) more = 1; else intr = 1; return; }
	p += 2; put(0); ex = mark; ap = mark; if (skip || dry) return;
	ap = mark + strlen(mark) + 1; v = expr(0); exsp(); ap = mark;
	if (*ex || intr) { if (!intr || *ex) bad("arithmetic: cannot understand this"); intr = 1; status = 1; return; }
	putn(v);
}
#define VAL 28	/* room for one of these */
static const char *__attribute__((noinline)) special(const char *n, u32 l, char *b)	/* what bash calculates */
{
	static const char s[] = "RANDOM\0UID\0EUID\0PPID\0HOSTNAME\0"; const char *q; int k = 0; char *e = b + VAL - 1, u[6][65]; u32 v = 0;
	for (q = s; *q && (strlen(q) != l || strncmp(q, n, l)); q += strlen(q) + 1) k++; if (!*q) return NULL;
	if (k == 4) { sys(NR_uname, u); u[1][VAL - 1] = 0; memcpy(b, u[1], VAL); return b; }
	if (!k) sys(384, &v, 2, 0), v &= 32767; else v = sys(k == 1 ? 199 : k == 2 ? 201 : NR_getppid);
	*e = 0; do *--e = '0' + v % 10; while (v /= 10); return e;
}
/* The value of $NAME, $1, $?.. at p, which moves on; b holds a number. NULL when it is not set. */
static const char *value(char *b)
{
	char *q = b + 11; u32 v; const char *n = p;
	if (*p && strchr("?$#!", *p)) { v = *p == '!' ? (u32)lastbg : *p == '?' ? (u32)status : *p == '$' ? (u32)sys(NR_getpid) : (u32)(npos ? npos - 1 : 0); p++; *q = 0; do *--q = '0' + v % 10; while (v /= 10); return q; }
	if (*p >= '0' && *p <= '9') { v = num(p, &p); return (int)v < npos ? pos[v] : v ? NULL : "sh"; }
	while (isname(*p)) p++;
	{ const char *s = getvar(n, p - n); return s ? s : special(n, p - n, b); }
}
static void operand(int end)		/* text up to the closing brace, or to `end`, expanded; * ? [ stand for patterns */
{
	int q = 0;
	for (; *p && (q || (*p != '}' && *p != end)); ) {
		if (*p == '\'' && q != '"') { q = q ? 0 : '\''; p++; }
		else if (*p == '"' && q != '\'') { q = q ? 0 : '"'; p++; }
		else if (*p == '$' && q != '\'') dollar(1);
		else if (*p == '\\' && q != '\'' && p[1]) p++, put(*p++);
		else if (!q && (*p == '*' || *p == '?' || *p == '[')) put(*p == '*' ? 1 : *p == '?' ? 2 : 3), p++;
		else put(*p++);
	}
}
static void plain(char *w) { for (; *w; w++) if (*w < 4) *w = "*?["[*w - 1]; }
static void brace(int q)		/* ${NAME} ${#NAME} ${NAME:-W} - := :+ :? # ## % %% ${NAME:FROM:LENGTH} */
{
	char b[VAL], *mark = ap; const char *s, *n; int len = 0, colon, op, old = skip; u32 l, k;
	p++; if (*p == '#' && p[1] != '}') len = 1, p++;
	n = p; s = value(b); l = p - n;
	if (len) { putn(s ? strlen(s) : 0); goto end; }
	if (*p == '}') { puts_(s, q); goto end; }
	if ((colon = *p == ':')) p++;
	op = *p;
	if (op && strchr("-=+?", op)) {
		int use = !s || (colon && !*s); if (op == '+') use = !use;
		p++; if (!use) skip = 1;
		if (op == '=' && use) { for (k = 0; k < l; k++) put(n[k]); put('='); }
		operand('}'); skip = old;
		if (!use) { ap = mark; if (op != '+') puts_(s, q); goto end; }
		put(0); ap--; plain(mark);
		if (op == '=' && !skip && !dry) { setvar(mark); memmove(mark, mark + l + 1, ap - mark - l); ap -= l + 1; }
		if (op == '?' && !skip && !dry) { fail(mark, 22); intr = 1; if (!interactive) exiting = 1; status = 1; }
		if (!q) for (char *x = mark; x < ap; x++) if (*x == ' ') split = 1;
	} else if (op == '#' || op == '%') {
		int all = p[1] == op; char *v, *r, c; p += 1 + all; operand('}'); put(0); v = ap; puts_(s, 1); put(0); l = strlen(v);
		for (k = 0, r = v; k <= l; k++) {
			u32 i = (op == '#') != all ? k : l - k;	/* the shortest first, or the longest */
			if (op == '#') { c = v[i]; v[i] = 0; if (fits(mark, v)) { v[i] = c; r = v + i; break; } v[i] = c; }
			else if (fits(mark, v + i)) { v[i] = 0; break; }
		}
		l = strlen(r); memmove(mark, r, l + 1); ap = mark; for (k = 0; k < l; k++) if (!q && mark[k] == ' ') split = 1;
		ap += l;
	} else if (colon) {			/* a part of it */
		int from, cnt; char *v; operand('}'); put(0); ex = mark; ap = mark + strlen(mark) + 1; from = expr(0); exsp(); cnt = *ex == ':' ? (ex++, expr(0)) : 1 << 20; ap = mark;
		l = s ? strlen(s) : 0; if (from < 0) from = from + (int)l > 0 ? from + (int)l : 0; if (from > (int)l) from = l;
		v = ap; puts_(s ? s + from : NULL, q); if (cnt >= 0 && ap - v > cnt) ap = v + cnt;
	} else if (op == '/') {			/* ${NAME/PATTERN/TEXT}, // for all */
		int all = p[1] == '/', did = 0; char *with, *v, *o, c; p += 1 + all; operand('/'); put(0); with = ap; if (*p == '/') p++, operand('}'); put(0); plain(with); v = ap; puts_(s, 1); put(0); o = ap;
		while (*v) { for (k = did && !all ? 0 : strlen(v); k; k--) { int hit; c = v[k]; v[k] = 0; hit = fits(mark, v); v[k] = c; if (hit) break; } if (k) puts_(with, 1), v += k, did = 1; else put(*v++); }
		put(0); l = strlen(o); memmove(mark, o, l + 1); ap = mark; puts_(mark, q);
	} else if (op == '^' || op == ',') {	/* capitals, small letters: the first one, or ^^ ,, all */
		char *v = ap; int all = p[1] == op; for (p += 1 + all; *p && *p != '}'; p++) ; puts_(s, q); for (; v < ap; v++) { if (op == '^' ? *v >= 'a' && *v <= 'z' : *v >= 'A' && *v <= 'Z') *v ^= 32; if (!all) break; }
	} else intr = 1;
end:	if (*p == '}') p++; else if (!*p) more = 1; else intr = 1;
}
static void dollar(int q)
{
	char b[VAL]; int i;
	p++;
	if (*p == '(') { if (p[1] == '(') p++, arith(); else p++, subst(')'); }
	else if (*p == '{') brace(q);
	else if (*p == '@' || *p == '*') { if (*p == '@' && q) many = 1; for (i = 1; i < npos; i++) { if (i > 1) put(*p == '@' && q ? 5 : ' '), split |= !q; puts_(pos[i], q); } p++; }
	else if (isname(*p) || (*p && strchr("?$#!", *p))) puts_(value(b), q);
	else put('$');
}
static void blanks(void)
{
	for (;;) {
		if (*p == ' ' || *p == '\t' || *p == '\r') p++;
		else if (*p == '\\' && p[1] == '\n') p += 2;
		else if (*p == '#') while (*p && *p != '\n') p++;
		else return;
	}
}
/* Next blank-separated field of *s, cut out in place; NULL at the end. */
static char *field(char **s)
{
	char *f = *s, *e; while (*f == ' ' || *f == '\n' || *f == '\t') f++;
	if (!*f) return NULL;
	for (e = f; *e && *e != ' ' && *e != '\n' && *e != '\t'; e++) ;
	*s = *e ? e + 1 : e; *e = 0; return f;
}
/* The next path that fits pattern w, behind the one that has been put together from `o` on; in every directory
 * the search goes on where `prev`, the last result, has its part of the name. */
static int seek(char *o, char *w, const char *prev, int deep)
{
	char name[NAMELEN], pat[NAMELEN], *at = ap, *q, *s; struct stat64 st; u32 n; int r;
	for (s = q = w; *q && *q > 3; q++) if (*q == '/') s = q + 1;	/* names without a pattern */
	if (!*q) s = q;
	while (w < s) put(*w++); *ap = 0;
	if (prev) prev += ap - at;
	if (!*w) return !prev && sys(NR_lstat64, o, &st) >= 0;
	for (n = 0; w[n] && w[n] != '/'; n++) ; if (n >= NAMELEN || deep > 5) return 0;
	memcpy(pat, w, n); pat[n] = 0; w += n; at = ap; name[0] = 0;
	if (prev) {
		for (n = 0; prev[n] && prev[n] != '/' && n < NAMELEN - 1; n++) name[n] = prev[n]; name[n] = 0;
		if (*w) { puts_(name, 1); if (seek(o, w, prev + n, deep + 1)) return 1; }
	}
	for (;;) {
		ap = at; *ap = 0; r = nextname(at > o ? o : ".", pat, name, name); if (r <= 0) return 0;
		puts_(name, 1); if (!*w || seek(o, w, NULL, deep + 1)) return 1;
	}
}
/* The match after `prev` (the word itself first, when nothing fits) as a new word, or NULL. */
static char *expand(char *w, const char *prev)
{
	char *o = ap;
	if (!seek(o, w, prev, 0)) { ap = o; if (prev) return NULL; puts_(w, 1); put(0); plain(o); return o; }
	put(0); return o;
}
static int isend(int c) { return c < 63 ? c >= 0 && ((c < 32 ? 0x2601u : 0x58000341u) >> (c & 31) & 1) : c == '|'; }	/* NUL and blanks, newline, ; & | < > ( ) */
/* {a,b} and {1..5}: the word is written out into a page, one form behind the other, and read from there. */
static char *forms; static const char *fback; static u8 mayform;	/* the page; where the text goes on; words may be written out here */
static const char *skim(const char *s)	/* behind the next letter, or behind what belongs together: quotes, $(..), ${..} */
{
	int q = *s, d = 0; if (q == '\\') return s + 1 + !!s[1];
	if (q == '\'' || q == '"' || q == '`') { for (s++; *s && *s != q; s++) if (*s == '\\' && q != '\'' && s[1]) s++; return s + !!*s; }
	if (q != '$' || (s[1] != '(' && s[1] != '{')) return s + 1;
	q = *++s; do if (*s == q) d++, s++; else if (*s == (q == '(' ? ')' : '}')) { s++; if (!--d) break; } else s = skim(s); while (*s);
	return s;
}
static const char *wordend(const char *s) { while (!isend(*s)) s = skim(s); return s; }
static int wholenum(const char *s, const char **e, int *v) { int neg = *s == '-'; s += neg; if (*s < '0' || *s > '9') return 0; *v = num(s, e); if (neg) *v = -*v; return 1; }
static const char *braces(const char *s, const char *e, const char **z, int *range)	/* the first of a word; *z is behind it */
{
	for (; s < e; s = skim(s)) if (*s == '{') {
		const char *t = s + 1; int d = 1, comma = 0, a; while (t < e) { if (*t == '{') d++; else if (*t == '}' && !--d) break; else if (*t == ',' && d == 1) comma = 1; t = skim(t); }
		if (t >= e) continue;
		*z = t + 1; *range = 0; if (comma) return s;
		{ const char *q; if (wholenum(s + 1, &q, &a) && q[0] == '.' && q[1] == '.' && wholenum(q + 2, &q, &a) && (q == t || (q[0] == '.' && wholenum(q + 2, &q, &a) && q == t))) { *range = 1; return s; } }
		if (t == s + 5 && s[2] == '.' && s[3] == '.' && isalpha_(s[1]) && isalpha_(s[4])) { *range = 2; return s; }
	}
	return NULL;
}
static void __attribute__((noinline)) writeout(const char *e)	/* from p to e */
{
	char *in, *out, *m = ap, *old = aend; const char *s, *b, *z, *t; int again = 1, rg, w, n, to, step; u32 l = e - p;
	if (!braces(p, e, &z, &rg) || !(forms = page())) return;
	in = forms; if (l > PAGE / 2 - 2) l = 0, over = 1; memcpy(in, p, l); in[l] = 0; fback = e;
	while (again) {
		out = in == forms ? in + PAGE / 2 : forms; ap = out; aend = out + PAGE / 2; again = 0;
		for (s = in; *s; s = *e ? e + 1 : e) {
			e = wordend(s); b = braces(s, e, &z, &rg);
			#define ALSO(x, y) do { const char *x_ = x; while (x_ < (y)) put(*x_++); } while (0)
			if (!b) { ALSO(s, e); put(' '); continue; }
			again = 1;
			if (rg) {
				if (rg == 2) n = b[1], to = b[4], step = 1, w = 0; else { wholenum(b + 1, &t, &n); w = (b[1] == '0' || (b[1] == '-' && b[2] == '0')) && t > b + 2 ? t - b - 1 : 0; wholenum(t + 2, &t, &to); step = 1; if (*t == '.') wholenum(t + 2, &t, &step); }
				if (step < 0) step = -step; if (!step) step = 1;
				for (;; n += n < to ? step : -step) { ALSO(s, b); if (rg == 2) put(n); else { char *a = ap; putn(n); while ((int)(ap - a) < w && ap < aend - 1) memmove(a + (n < 0) + 1, a + (n < 0), ap - a - (n < 0)), a[n < 0] = '0', ap++; } ALSO(z, e); put(' '); if (over || (n < to ? to - n : n - to) < step) break; }
			} else for (t = b + 1; t < z; t++) { const char *a = t; int d = 0; for (; d || (*t != ',' && t < z - 1); t = skim(t)) d += (*t == '{') - (*t == '}'); ALSO(s, b); ALSO(a, t); ALSO(z, e); put(' '); }
		}
		*ap = 0; in = out; if (over) break;
	}
	ap = m; aend = old; p = in;
}
/* Reads one expanded word into the arena; NULL at an operator or the end. */
static char *word(void)
{
	char *w; int q = 0, sp = 0;
	blanks(); glob = many = 0;
	if (fback && !*p) { sys(NR_munmap, forms, PAGE); p = fback; fback = NULL; blanks(); }
	if (mayform && !fback && !skip && !dry) {	/* most words have neither { nor quotes: seen at once */
		const char *q = p; while ((u8)(*q - '%') < 86 && *q != '\'' && !isend(*q) && *q != '\\' && *q != '`') q++;
		if (*q == '$' && q[1] != '(' && q[1] != '{') while ((u8)(*q - '$') < 87 && *q != '\'' && !isend(*q) && *q != '\\' && *q != '`') q++;
		if (!isend(*q) && !isassign(p)) writeout(wordend(p));
	}
	mayform = 0;
	if (isend(*p)) return NULL;
	for (w = ap; *p && (q || !isend(*p)); ) {
		if (*p == '\'' && q != '"') { q = q ? 0 : '\''; p++; }
		else if (*p == '"' && q != '\'') { q = q ? 0 : '"'; p++; }
		else if (*p == '$' && q != '\'') { if (p[1] == '\'' && !q) {	/* $'a\n' */
				int ch; for (p += 2; *p && *p != '\''; ) if (*p == '\\' && p[1] == '\'') put('\''), p += 2; else if (*p == '\\' && p[1]) p = escape(p + 1, &ch), put(ch); else put(*p++);
				if (*p) p++; else more = 1;
				continue;
			}
			split = 0; dollar(q); if (!q) sp |= split; }
		else if (*p == '`' && q != '\'') { split = 0; p++; subst('`'); if (!q) sp |= split; }
		else if (*p == '\\' && q == '"' && !strchr("$`\"\\\n", p[1])) { put(*p++); }
		else if (*p == '\\' && q != '\'' && p[1]) { p++; if (*p != '\n') put(*p); p++; }
		else if (!q && (*p == '*' || *p == '?' || (*p == '[' && p[1] && !isend(p[1])))) { put(*p == '*' ? 1 : *p == '?' ? 2 : 3); p++; glob = 1; }
		else if (*p == '~' && !q && (ap == w || ap[-1] == '=') && (isend(p[1]) || p[1] == '/')) { p++; puts_(getvar("HOME", 4), 1); }
		else put(*p++);
	}
	if (q) more = 1;
	put(0); split = sp;
	return w;
}
static int peek(const char *k) { const char *a = p, *b = k; while (*b && *a == *b) a++, b++; return !*b && (!isalpha_(*k) || isend(*a)) && (*k != '{' || isend(p[1])); }
static int eat(const char *k) { blanks(); if (!peek(k)) return 0; p += strlen(k); return 1; }
static void space(void) { for (;;) { blanks(); if (*p == '\n') { if (p == hd_nl) p = hd_end, hd_nl = NULL; else p++; } else if (*p == ';' && p[1] != ';') p++; else return; } }

/* ---- running programs ---- */
static void on_tty(int raw)
{
	struct termios t = cooked;
	if (!tty) return;
	if (raw) t.l &= ~(1 | 2 | 8);	/* no ISIG ICANON ECHO */
	t.cc[6] = 1; t.cc[5] = 0;
	sys(NR_ioctl, 0, 0x5403, &t);
}
struct redir { char *in, *out, *err; int here; u8 append, eapp, dup, n, to[3], op[3]; char *more[3]; };	/* dup: 1 = 2>&1 after >FILE, 2 = 2>&1 before it, 3 = >&2 */
/* more: what the others cannot say, as 3<FILE 4>&1 <&3 3<&- 5<>FILE: to is the number, op one of < > a (>>) w (<>) & */
struct cmd { char **argv; int argc, max; struct redir r; };	/* max: room in argv, without the end */
static const char *find(const char *n, char *b)
{
	struct stat64 st; const char *d = getvar("PATH", 4); u32 l = strlen(n), k;
	if (strchr(n, '/')) return n;
	for (; d && *d; d += k + (d[k] == ':')) {
		for (k = 0; d[k] && d[k] != ':'; k++) ;
		if (k + l + 2 < 96) { memcpy(b, d, k); b[k] = '/'; memcpy(b + k + 1, n, l + 1);
			if (sys(NR_stat64, b, &st) >= 0 && ISREG(st.mode)) return b; }
	}
	return NULL;
}
static int into(const char *f, int append, int to)
{
	int fd = sys(NR_open, f, 0101 | (append ? 02000 : 01000), 0644);
	if (fd < 0) return fail(f, fd), -1;
	sys(NR_dup2, fd, to); sys(NR_close, fd); return 0;
}
static int others(struct redir *c, int first)	/* 3>&1 comes before the usual ones, all else after them */
{
	int i; long r; for (i = 0; i < c->n; i++) {
		int to = c->to[i], op = c->op[i]; const char *w = c->more[i]; if (!op || first != (op == '&' && to > 2)) continue;
		if (op == '&') { if (*w == '-') { sys(NR_close, to); continue; } if ((r = *w == '0' + to ? sys(221, to, 1, 0) : sys(NR_dup2, *w - '0', to)) < 0) return fail(w, r), -1; continue; }
		if ((r = sys(NR_open, w, op == '<' ? 0 : op == '>' ? 01101 : op == 'a' ? 02101 : 0102, 0644)) < 0) return fail(w, r), -1;
		if (r != to) sys(NR_dup2, r, to), sys(NR_close, r);
	}
	return 0;
}
static int apply(struct redir *c)		/* the redirections, in this process */
{
	int fd; if (c->n && others(c, 1)) return -1;
	if (c->in) { if ((fd = sys(NR_open, c->in, 0, 0)) < 0) return fail(c->in, fd), -1; sys(NR_dup2, fd, 0); sys(NR_close, fd); }
	if (c->here) sys(NR_dup2, c->here, 0);
	if (c->dup == 2) sys(NR_dup2, 1, 2);
	if (c->out && into(c->out, c->append, 1)) return -1;
	if (c->err && into(c->err, c->eapp, 2)) return -1;
	if (c->dup == 1) sys(NR_dup2, 1, 2);
	if (c->dup == 3) sys(NR_dup2, 2, 1);
	return c->n ? others(c, 0) : 0;
}
static int redirected(struct redir *c) { return c->in || c->here || c->out || c->err || c->dup || c->n; }
static void save(struct redir *c, int *old)	/* 0, 1, 2 and what `more` changes, each put away behind the others */
{ int i; flush(); for (i = 0; i < 6; i++) { long r = i < 3 ? sys(221, i, 1030, 10) : 0; if (i >= 3 && i - 3 < c->n && c->to[i - 3] > 2) { r = sys(221, c->to[i - 3], 1030, 10); r = (r < 0 ? 0 : r + 1) << 4 | c->to[i - 3]; } old[i] = r; } }
static int keep(struct redir *c, int *old)	/* the same, with the way back */
{ save(c, old); return apply(c); }
static void back(int *old)
{ int i; flush(); for (i = 0; i < 6; i++) { int to = i < 3 ? i : old[i] & 15, was = i < 3 ? old[i] : (old[i] >> 4) - 1; if (was >= 0) sys(NR_dup2, was, to), sys(NR_close, was); else if (to > 2) sys(NR_close, to); } }
static void done(struct redir *c) { if (c->here) sys(NR_close, c->here), c->here = 0; }
static u8 held;				/* SIGPIPE is held back */
/* Jobs: every command line at a terminal is a group of its own, and one group at a time has the terminal. */
static struct { int pg; u8 stopped; char name[19]; } jobs[5]; static int mypg, grp; static u8 halted;	/* mypg: 0 without a terminal */
static void front(int pg) { if (mypg) sys(NR_ioctl, 2, 0x5410, &pg); }
static int job(const char *n, int stopped)	/* a new one in the list: its number */
{ int i, k; for (i = 0; i < 4 && jobs[i].pg; i++) ; jobs[i].pg = grp; jobs[i].stopped = stopped; for (k = 0; k < 18 && n[k]; k++) jobs[i].name[k] = n[k]; jobs[i].name[k] = 0; return i + 1; }
static int which(const char *s)	/* %2 or 2; without: the last one */
{ int i; if (s) { i = num(s + (*s == '%'), NULL); return i > 0 && i < 6 && jobs[i - 1].pg ? i - 1 : -1; } for (i = 4; i >= 0 && !jobs[i].pg; i--) ; return i; }
static void joblist(int all) { int i; for (i = 0; i < 5; i++) if (jobs[i].pg) { int gone = sys(NR_kill, -jobs[i].pg, 0) < 0; if (all || gone) pf("[%d]  %-8s %s\n", i + 1, gone ? "Done" : jobs[i].stopped ? "Stopped" : "Running", jobs[i].name); if (gone) jobs[i].pg = 0; } }
/* Opening a named pipe waits for the other side, and until exec the child holds up this process: so the program is
 * started by a shell of its own, `sh -c 'exec "$@" <PIPE'`, which can wait alone. */
static int isfifo(const char *f) { struct stat64 st; return f && sys(NR_stat64, f, &st) >= 0 && (st.mode & S_IFMT) == 0010000; }
static void __attribute__((noinline)) aside(struct cmd *c)
{
	char *t = ap, *o; const char *in = isfifo(c->r.in) ? c->r.in : NULL, *out = isfifo(c->r.out) ? c->r.out : NULL; if ((!in && !out) || c->argc > c->max - 5 || (in && strchr(in, '\'')) || (out && strchr(out, '\''))) return;
	o = t; puts_("exec \"$@\"", 1); if (in) puts_(" <'", 1), puts_(in, 1), put('\''), c->r.in = NULL; if (out) puts_(" >'", 1), puts_(out, 1), put('\''), c->r.out = NULL; put(0);
	memmove(c->argv + 4, c->argv, 4 * (c->argc + 1)); c->argv[0] = "sh"; c->argv[1] = "-c"; c->argv[2] = o; c->argv[3] = "sh"; c->argc += 4;
}
static void __attribute__((noinline)) hint(const char *n)	/* what others have, and how it is done here */
{
	static const char h[] = "python python3 pip node perl \0PicoLyne reads like Python: picolyne, man picolyne\0" "make cmake \0a script does it here: nano build.sh; sh build.sh\0" "git \0there is no git here; from another computer: git archive HEAD | ssh root@pico.local 'tar xf - -C DIR'\0"
		"rsync \0tar and ssh do it: tar czf - DIR | ssh me@pc 'tar xzf -'\0" "locate \0find / -name '*WORD*'\0" "traceroute mtr nmap \0ping, nslookup and nc -z HOST PORT are here\0" "nmcli iwconfig iwlist netplan \0wifi does it: wifi scan, wifi join NAME\0" "ufw iptables nft \0nothing listens but what you start: SSH, web on, serve\0"
		"usermod groupadd chsh gpasswd \0nano /etc/group; adduser makes users\0" "lsusb lspci lsmod \0pinout, i2c scan and lscpu show what is there\0" "at batch \0crontab -e, or once: (sleep 2h; COMMAND) &\0" "emacs pico micro \0nano and vi are here\0" "docker snap flatpak brew \0pkg search shows what there is\0" "netstat ss lsof \0who shows who is connected, ps what runs\0" "zip 7z xz bzip2 \0tar czf x.tgz DIR packs, gzip makes smaller\0" "jq \0in PicoLyne: json(text, \"main.temp\")\0" "wget2 aria2c \0wget and curl are here\0";
	const char *q, *w; u32 l = strlen(n); for (q = h; *q; q += strlen(q) + 1, q += strlen(q) + 1) for (w = q; (w = strstr(w, n)); w += l) if (w[l] == ' ' && (w == q || w[-1] == ' ')) { me = ""; bad(q + strlen(q) + 1); me = "sh"; return; }
}
static int spawn(struct cmd *c, int in, int out, int bg, int last)
{
	if (c->r.in || c->r.out) aside(c);
	if (!strcmp(c->argv[0], "kill")) { int i, k; for (i = 1; i < c->argc; i++) if (c->argv[i][0] == '%' && (k = which(c->argv[i])) >= 0) { char *z = ap + 12; u32 v = jobs[k].pg; put(0); if (z < aend) { ap = z; *--z = 0; do *--z = '0' + v % 10; while (v /= 10); c->argv[i] = z; } } }
	char b[96]; const char *path = find(c->argv[0], b); int pid; volatile long err = 0;
	if (!path) { status = 127; if (!c->r.err && !(c->r.dup && c->r.out)) fail(c->argv[0], strchr(c->argv[0], '/') ? 2 : 127), hint(c->argv[0]); return -1; }
	flush();
	if (last || !(pid = vfork())) {
		if (mypg) { sys(NR_setpgid, 0, grp); if (!bg) front(grp ? grp : sys(NR_getpid)); }
		if (interactive || held || traps) { u32 none[2] = { 0, 0 }; sys(NR_sigprocmask, 2, none, 0, 8); }
		if (bg) { if (!mypg) sys(NR_setpgid, 0, 0); if (!in && interactive && !c->r.in) { int fd = sys(NR_open, "/dev/null", 0, 0); if (fd > 0) sys(NR_dup2, fd, 0), sys(NR_close, fd); } }
		if (in != 0) sys(NR_dup2, in, 0), sys(NR_close, in);
		if (out != 1) sys(NR_dup2, out, 1), sys(NR_close, out);
		if (apply(&c->r)) sys(NR_exit, 1);
		err = sys(NR_execve, path, c->argv, env_);
		if (err == -8 && c->argc < c->max) {	/* a script without #! */
			memmove(c->argv + 1, c->argv, 4 * (c->argc + 1)); c->argv[0] = "sh"; c->argv[1] = (char *)path;
			err = sys(NR_execve, "/bin/sh", c->argv, env_);
		}
		if (last) fail(c->argv[0], err);
		sys(NR_exit, 126);
	}
	if (err) fail(c->argv[0], err);
	if (pid < 0) { status = 1; return fail("vfork", pid), -1; }
	if (!grp) grp = pid;
	return pid;
}
static u8 idle;				/* `wait`, which a trap ends */
static void await(int pid)
{
	int st = 0, r;
	if (trapped) {	/* sleeps until a program ends or a signal comes; SIGCHLD is held back, too */
		u32 set[2] = { listens() | 1 << 16, 0 };
		while (!(r = sys(NR_wait4, pid, &st, mypg ? 3 : 1, 0))) if ((r = sys(NR_sigtimedwait, set, 0, NULL, 8)) > 0 && r != 17) { hear(r); if (exiting || (idle && caught)) { status = 128 + r; return; } }
	} else while ((r = sys(NR_wait4, pid, &st, mypg ? 2 : 0, 0)) == -4) ;
	pending();
	if (r < 0) return;
	if ((st & 255) == 127) { halted = intr = 1; status = 148; return; }	/* Ctrl-Z */
	if (st & 127) { int s = st & 127; status = 128 + s; if (interactive && s != 2 && s != 13) { struct termios t; ps(term(0, &t) && !(t.l & 2) ? "\033[?1049l\033[?1002l\033[?1006l\033[?2004l\033[?25h\033[0m" : "\033[?25h\033[0m"); }	/* a full-screen program did not get to it: it left the keys raw. Others get no ?1049l, minicom 2.8 crashes at one without ?1049h */
		if (s == 2) { if (!(trapped & 4)) intr = 1; ps("\n"); } else if (s == 13) ;	/* the reader left, as in `cat x | head` */
		else if (!interactive && s == 15) ;
		else if (s == 9) ps("Killed\n"); else if (s == 15) ps("Terminated\n"); else if (s == 16) ps("Not enough memory to start it (see free)\n"); else if (s == 11 || s == 7 || s == 4) ps("Segmentation fault (see dmesg)\n"); else pf("Killed by signal %u\n", s); flush(); }
	else status = st >> 8 & 255;
}
static void arg(struct cmd *c, char *w) { if (c->argc < c->max) c->argv[c->argc++] = w, c->argv[c->argc] = NULL; else over = 1; }
/* A shell for a piece of text: it gets the functions as one string, and $1.. */
static void subshell(struct cmd *c, char *text)
{
	int i; arg(c, "sh"); if (nfuncs) arg(c, "-F"), arg(c, funcs);
	arg(c, "-c"); arg(c, text); for (i = 0; i < npos; i++) arg(c, pos[i]);
	if (!npos) arg(c, "sh");
}
static void onestring(int on) { u32 i; for (i = 0; i + 1 < nfuncs; i++) if (funcs[i] == (on ? 0 : 6)) funcs[i] = on ? 6 : 0; }
/* The text for a sub-shell ends where `end` points. Inside a function it is copied, because the functions go along whole. */
static char *copied(struct cmd *c, const char *end)
{
	char *g, **t = &c->argv[nfuncs ? 4 : 2]; u32 n = end - *t;
	if (!nfuncs || *t < funcs || *t >= funcs + nfuncs || !(g = page())) return NULL;
	memcpy(g, *t, n); g[n] = 0; *t = g; return g;
}
static int syntax(void)
{
	if (!more && !dry) { char near[16]; u32 i; flush(); for (i = 0; i < 15 && p[i] && p[i] != '\n'; i++) near[i] = p[i]; near[i] = 0; ofd = 2; pf("sh: syntax error near '%s'\n", near); flush(); ofd = 1; status = 2; if (!interactive) exiting = 1; }
	intr = 1; return -1;
}
static struct { const char *from, *to; } whole;	/* text of a loop or a function that was read to its end already, and starts nothing in the background */
static void known(const char *a, const char *b)
{ const char *c; whole.from = a; whole.to = b; for (c = a; c < b; c++) if (*c == '&') { if (c[1] == '&') c++; else if (c[1] != '>' && (c == a || (c[-1] != '>' && c[-1] != '<'))) whole.to = a; } }
static int iscompound(void) { return strchr("iwufc{", *p) && peek("if") || peek("while") || peek("until") || peek("for") || peek("case") || peek("{"); }
static char *cut, cutc;			/* source text cut short while a sub-shell reads it */
static const char *ctop;		/* a loop, an if, ..: where it begins */
/* $(..) or `..`: p is behind the opening. What the text prints becomes part of the word, without the last newlines. */
static void subst(int end)
{
	const char *q = p; int depth = 1, quote = 0, fd[2], pid, i, n; char b[64], *from = ap; struct cmd c;
	for (; *p; p++) {
		if (quote) { if (*p == quote) quote = 0; else if (*p == '\\' && quote == '"' && p[1]) p++; continue; }
		if (*p == '\\' && p[1]) p++;
		else if (end == '`') { if (*p == '`') break; }
		else if (*p == '\'' || *p == '"') quote = *p;
		else if (*p == '(') depth++;
		else if (*p == ')' && !--depth) break;
	}
	if (!*p) { more = 1; return; }
	p++;
	if (skip || dry) return;
	ap = (char *)(((u32)ap + 3) & ~3u); c.argv = (char **)ap; c.max = (aend - ap) / 4 - 1; if (c.max < 8) { over = 1; return; }
	c.argc = 0; memset(&c.r, 0, sizeof c.r); subshell(&c, (char *)q); ap = from;
	if (over || sys(NR_pipe2, fd, 02000000) < 0) return;
	{ char *g = copied(&c, p - 1), z = p[-1]; if (!g) ((char *)p)[-1] = 0; onestring(1); pid = spawn(&c, 0, fd[1], 0, 0); onestring(0); if (g) sys(NR_munmap, g, PAGE); else ((char *)p)[-1] = z; }
	sys(NR_close, fd[1]);
	while ((n = sys(NR_read, fd[0], b, sizeof b)) > 0) for (i = 0; i < n; i++) if (b[i] > 5 || b[i] < 0) put(b[i]);
	sys(NR_close, fd[0]); if (pid > 0) await(pid);
	while (ap > from && ap[-1] == '\n') ap--;
	for (; from < ap; from++) if (*from == ' ' || *from == '\n' || *from == '\t') split = 1;
}
/* <<END: the text goes through a file in /tmp that has no name any more */
static int heredoc(struct redir *c)
{
	char *w, name[24] = "/tmp/.here"; const char *s, *e, *o = p, *b; int tabs = 0, raw = 0, fd; u32 l; char *mark = ap;
	if (*p == '<') { p++; if (!(w = word())) return -1; s = NULL; goto file; }	/* <<<WORD */
	if (*p == '-') tabs = 1, p++;
	blanks(); for (b = p; !isend(*p); p++) if (*p == '\'' || *p == '"' || *p == '\\') raw = 1;
	p = b; if (!(w = word())) return -1;
	l = strlen(w); s = hd_nl && hd_nl >= p && !strchr(o, '\n') ? hd_end : hd_nl && strchr(p, '\n') == hd_nl ? hd_end : strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL;
	if (!s) { more = 1; return -1; }
	for (e = s; ; e = b + 1) {
		const char *t = e; while (tabs && *t == '\t') t++;
		b = strchr(e, '\n'); if (!strncmp(t, w, l) && (t[l] == '\n' || !t[l])) break;
		if (!b) { more = 1; return -1; }
	}
	hd_nl = strchr(p, '\n'); hd_end = b ? b + 1 : e + strlen(e); ap = mark;
	if (skip || dry) return 1;
file:	if (skip || dry) return 1;
	{ u32 n = sys(NR_getpid), k = 10; do name[k++] = '0' + n % 10; while (n /= 10); name[k] = 0; }
	if ((fd = sys(NR_open, name, 01302, 0600)) < 0) return fail(name, fd), -1;
	flush(); ofd = fd;
	if (!s) ps(w), pc('\n');
	else for (o = p, p = s; p < e; ) {
		if (tabs && (p == s || p[-1] == '\n')) while (*p == '\t') p++;
		if (p >= e) break;
		if (raw) pc(*p++);
		else if (*p == '\\' && p[1] && strchr("$`\\", p[1])) p++, pc(*p++);
		else if (*p == '$' || *p == '`') { ap = mark; if (*p == '$') dollar(1); else p++, subst('`'); put(0); flush(); ofd = fd; ps(mark); ap = mark; }
		else pc(*p++);
	}
	flush(); ofd = 1; if (s) p = o; sys(NR_unlink, name); sys(NR_lseek, fd, 0, 0); done(c); c->here = fd; c->in = NULL; return 1;
}
/* One redirection: 1 when there was one, 0 when not, -1 when it is wrong. */
static int redir(struct redir *c)
{
	int e = 0, a, both = 0; char *w; const char *q;
	blanks(); a = *p >= '0' && *p <= '9' ? *p - '0' : -1; q = p + (a >= 0);
	if ((*q == '<' || *q == '>') && (a > 2 || !a || (*q == '<' ? (q[1] == '&' || q[1] == '>') : q[1] == '&' && q[2] != (a == 2 ? '1' : '2')))) {
		int to = a >= 0 ? a : *q == '>', op = *q; p = q + 1;
		if (*p == '&') op = '&', p++; else if (op == '<' && *p == '>') op = 'w', p++; else if (op == '>' && *p == '>') op = 'a', p++; else if (op == '>' && *p == '|') p++;
		if (!(w = word())) return -1; plain(w); if (skip || dry) return 1;
		if (op == '&' && a < 0 && to == 1 && !(*w >= '0' && *w <= '9' && !w[1]) && strcmp(w, "-")) { c->out = w; c->append = 0; c->dup = 1; return 1; }	/* >&FILE */
		if (c->n == 3 || (op == '&' && ((*w < '0' || *w > '9') && *w != '-'))) return -1;
		c->to[c->n] = to; c->op[c->n] = op; c->more[c->n++] = w; return 1;
	}
	if (*p == '<' && p[1] == '<') { p += 2; return heredoc(c); }
	if (*p == '<') { p++; if (!(c->in = word())) return -1; plain(c->in); return 1; }
	if (*p == '&' && p[1] == '>') both = 1, p++;
	else if ((*p == '1' || *p == '2') && p[1] == '>') e = *p == '2', p++;
	if (*p != '>') return 0;
	a = *++p == '>'; if (a) p++; else if (*p == '|') p++;
	if (*p == '&') { p++; if (*p != (e ? '1' : '2')) return -1; p++; c->dup = !e ? 3 : c->out ? 1 : 2; return 1; }
	if (!(w = word())) return -1;
	plain(w); if (e) c->err = w, c->eapp = a; else c->out = w, c->append = a;
	for (a = 0; a < c->n; a++) if (c->to[a] == 1 + e) c->op[a] = 0;	/* the last one counts */
	if (both) c->dup = 1;
	return 1;
}
/* Parses one command. A loop, an if, .. in a pipe or in the background and ( .. ) become `sh -c 'text'`. */
static int simple(struct cmd *c)
{
	char *w, *t = NULL, *mf = NULL; int r, literal = 1;
	cut = NULL; ctop = NULL; blanks();
	if (*p == '(' && p[1] == '(') { p += 2; mf = formula(')'); put(0); if (*p != ')' || p[1] != ')') { if (!*p) more = 1; return -1; } p += 2; }	/* ((X)) is let 'X' */
	else if (*p == '(') { w = ap; t = (char *)++p; if (list(0, (const char *const[]){ ")", 0 }) < 0) return -2; ap = w; cut = (char *)p - 1; cutc = *cut; }
	else if (iscompound()) { w = ap; t = (char *)p; if (compound(0) < 0) return -2; ap = w; cut = (char *)p; cutc = *p; }
	c->argc = 0; c->argv[0] = NULL; memset(&c->r, 0, sizeof c->r); if (t) ctop = cut == p ? t : NULL, subshell(c, t);	/* c was in use for what is inside */
	if (mf) arg(c, "let"), arg(c, mf), literal = 0;
	for (;;) {
		if (c->argc && !strcmp(c->argv[0], "[[") && !t && strcmp(c->argv[c->argc - 1], "]]")) {	/* here && ( < and others are words, and nothing is split */
			const char *o = c->argv[c->argc - 1]; blanks(); while (*p == '\n') p++, blanks(); if (!*p) { more = 1; return -1; }
			w = ap; r = !strcmp(o, "=~");
			if (r) { while (*p && *p != ' ' && *p != '\n') if (*p == '$') dollar(1); else if (*p == '"' || *p == '\'') { int q = *p++; while (*p && *p != q) if (*p == '$' && q == '"') dollar(1); else put(*p++); if (*p) p++; } else put(*p++); put(0); }
			else if (((*p == '&' || *p == '|') && p[1] == *p) || (*p == '=' && p[1] == '~')) put(*p++), put(*p++), put(0); else if (*p == '(' || *p == ')' || *p == '<' || *p == '>') put(*p++), put(0);
			else if (!(w = word())) return -1; else if (strcmp(o, "==") && strcmp(o, "=") && strcmp(o, "!=")) plain(w);
			arg(c, w); literal = 0; continue;
		}
		if ((r = redir(&c->r)) < 0) return -1;
		if (r) continue;
		{ char **sa = sofar; int sn = nsofar; if (literal && c->argc && isassign((const char *)p)) sofar = c->argv, nsofar = c->argc; mayform = 1; w = word(); sofar = sa; nsofar = sn; } if (!w) break;
		if (t) return -1;
		if (literal && isassign(w)) { plain(w); arg(c, w); continue; }
		literal = 0;
		if (many) {		/* "$@": one item each */
			char *q; if (npos < 2 && !*w) continue;
			plain(w); while ((q = strchr(w, 5))) { *q = 0; arg(c, w); w = q + 1; }
			arg(c, w); continue;
		}
		if (split && !skip) { char *f, *rest = w; while ((f = field(&rest))) plain(f), arg(c, f); continue; }
		if (glob && !skip) {
			char *g = NULL;
			while ((g = expand(w, g))) arg(c, g);
			continue;
		}
		plain(w);
		if (!*w && !skip && p[-1] != '"' && p[-1] != '\'') continue;	/* an empty $X without quotes is no word at all */
		arg(c, w);
	}
	return !(c->argc || redirected(&c->r)) ? -1 : 0;
}
/* ---- commands of the shell itself ---- */
static void print_sorted(void) { int i; for (i = 0; env_[i]; i++) pf("%s\n", env_[i]); }
static const char *function(const char *n)	/* its text */
{ u32 i; for (i = 0; i < nfuncs; ) { const char *b = funcs + i + strlen(funcs + i) + 1; if (!strcmp(funcs + i, n)) return b; i = b + strlen(b) + 1 - funcs; } return NULL; }
static void define(const char *n, u32 l, const char *b, u32 k)
{
	u32 i, m; char *o;
	if (!funcs && !(funcs = page())) { fail("sh", 12); return; }
	for (i = 0; i < nfuncs; i += m) { o = funcs + i; m = strlen(o) + 1; m += strlen(o + m) + 1; if (strlen(o) == l && !strncmp(o, n, l)) { memmove(o, o + m, nfuncs - i - m); nfuncs -= m; break; } }
	if (!b) return;
	if (nfuncs + l + k + 2 > PAGE) { bad("no room for this function"); status = 1; return; }
	o = funcs + nfuncs; memcpy(o, n, l); o[l] = 0; memcpy(o + l + 1, b, k); o[l + 1 + k] = 0; nfuncs += l + k + 2; status = 0;
}
int echo_main(int, char **), printf_main(int, char **), test_main(int, char **);
static void within(const char *text)	/* runs a piece of text in the middle of another */
{ const char *o = p, *hn = hd_nl, *he = hd_end; char *m = ap; p = text; list(1, NULL); if (more) more = 0, syntax(); p = o; ap = m; hd_nl = hn; hd_end = he; }
static void call(const char *body, struct cmd *c)
{
	char **op = pos, **a; int on = npos, i; const char *o = p, *hn = hd_nl, *he = hd_end; char *m = ap;
	ap = (char *)(((u32)ap + 3) & ~3u); a = (char **)ap; ap += 4 * (c->argc + 1);
	if (ap > aend - 32) { ap = m; bad("functions are nested too deeply"); intr = 1; status = 1; return; }
	for (i = 0; i < c->argc; i++) a[i] = c->argv[i];
	if (npos) a[0] = pos[0];
	pos = a; npos = c->argc; p = body; status = 0; pending(); block(1); ret = 0; pos = op; npos = on; p = o; ap = m; hd_nl = hn; hd_end = he;
}
static int read_builtin(struct cmd *c)	/* read [-rs] [-p TEXT] NAME.. */
{
	char *reply[2];
	char **v = c->argv + 1, *m = ap, *b, *e; int raw = 0, quiet = 0, n = 0, eof = 0, esc = 0; const char *ifs = getvar("IFS", 3); u8 ch; struct { int fd; short ev, re; } pl = { 0, 1, 0 }; struct termios t;
	for (; *v && v[0][0] == '-'; v++) { if (strchr(*v, 'r')) raw = 1; if (strchr(*v, 's')) quiet = 1; if (strchr(*v, 'p') && v[1]) { flush(); ofd = 2; ps(*++v); flush(); ofd = 1; } }
	quiet = quiet && term(0, &t); if (quiet) { struct termios u = t; u.l &= ~8; sys(NR_ioctl, 0, 0x5402, &u); }
	if (!ifs) ifs = " \t\n";
	for (b = ap; ; ) {
		while ((interactive || trapped) && sys(NR_poll, &pl, 1, 200) == 0 && !pending() && !caught && !exiting) ;
		if (intr || caught || exiting || sys(NR_read, 0, &ch, 1) != 1) { eof = 1; break; }
		if (!esc && ch == '\\' && !raw) { esc = 1; continue; }
		if (ch == '\n') { if (esc) { esc = 0; continue; } break; }
		put(ch); esc = 0;
	}
	if (quiet) sys(NR_ioctl, 0, 0x5402, &t), ps("\n");
	put(0); e = ap; over = 0; if (!*v) reply[0] = "REPLY", reply[1] = NULL, v = reply;
	for (; *v; v++, n++) {
		char *f; while (*b && *b <= ' ' && strchr(ifs, *b)) b++;
		f = b;
		if (v[1]) { while (*b && !strchr(ifs, *b)) b++; if (*b) *b++ = 0; }
		else { char *z = b + strlen(b); while (z > b && z[-1] <= ' ' && strchr(ifs, z[-1])) *--z = 0; }
		ap = e; puts_(*v, 1); put('='); puts_(f, 1); put(0); setvar(e);
	}
	ap = m; return eof && !*m ? 1 : eof;
}
static const char names[] = "cd\0pwd\0exit\0export\0set\0unset\0wait\0:\0.\0source\0read\0shift\0break\0continue\0return\0eval\0exec\0type\0command\0history\0local\0umask\0logout\0alias\0unalias\0jobs\0fg\0bg\0trap\0let\0readonly\0declare\0typeset\0ulimit\0disown\0getopts\0true\0false\0echo\0printf\0test\0[\0[[\0";
#define APPLET 36			/* from here on they exist as programs too */
static int own(const char *n)	/* the number of a command that the shell has itself, or -1; the last four answers are kept */
{
	static struct { char n[7]; signed char k; } last[4]; static u8 turn; const char *q = names; int k, i, l, r = -1;
	for (i = 0; i < 4; i++) if (*last[i].n == *n && *n && !strcmp(last[i].n, n)) return last[i].k;
	for (k = 0; *q; k++) { const char *a = n; while (*q && *q == *a) q++, a++; if (*q == *a) { r = k; break; } while (*q++) ; }
	if ((l = strlen(n)) < 7) memcpy(last[turn].n, n, l + 1), last[turn].k = r, turn = (turn + 1) & 3;
	return r;
}
static int __attribute__((noinline)) cd(const char *d)
{
	char b[108], t[100]; int r;
	if (d && !strcmp(d, "-")) { d = getvar("OLDPWD", 6); if (d) pf("%s\n", d); }
	if (!d) return fail("HOME", 2);
	if (strlen(d) > 99) return fail(d, 36);
	memcpy(t, d, strlen(d) + 1); memcpy(b, "OLDPWD=", 8); sys(NR_getcwd, b + 7, 100);
	if ((r = sys(NR_chdir, t)) < 0) { me = "cd"; fail(t, r); me = "sh"; return 1; }
	setvar(b); memcpy(b, "PWD=", 5); sys(NR_getcwd, b + 4, 100); setvar(b); return 0;
}
static int __attribute__((noinline)) type(char **v, int n, int say)
{
	char b[96]; int i, ret = 0; const char *f;
	for (i = 0; i < n; i++) {
		if (function(v[i])) pf(say ? "%s is a function\n" : "%s\n", v[i]); else if (own(v[i]) >= 0) pf(say ? "%s is a shell builtin\n" : "%s\n", v[i]);
		else if ((f = find(v[i], b))) { if (say) pf("%s is %s\n", v[i], f); else pf("%s\n", f); } else { ret = 1; if (say) pf("%s: not found\n", v[i]); }
	}
	return ret;
}
int signum(const char *s); const char *signame(int n);
static int trap(char **v, int n)	/* trap TEXT SIGNAL..   trap - SIGNAL..   trap */
{
	u32 zero[5] = { 0 }, none[5] = { 1 }, set[2] = { 0, 0 }; const char *t = NULL; int i, k, ret = 0;
	if (n && (!strcmp(*v, "-p") || !strcmp(*v, "--"))) v++, n--;
	if (n && !strcmp(*v, "-l")) { char *w[] = { "kill", "-l", NULL }; flush(); return run(w); }
	if (!n) { for (i = 0; i < 16; i++) if (trapped >> i & 1) { ps("trap -- '"); for (t = traps + 256 * i; *t; t++) if (*t == '\'') ps("'\\''"); else pc(*t); pf("' %s\n", signame(i)); } return 0; }
	if (n > 1 && !(**v >= '0' && **v <= '9')) t = *v++, n--; if (t && !strcmp(t, "-")) t = NULL;
	if (t && strlen(t) > 255) return bad("trap: too long; put it into a function");
	if (t && !traps && !(traps = page())) return fail("trap", 12);
	for (i = 0; i < n; i++) {
		if ((k = signum(v[i])) < 0 || k > 15 || k == 9) { fail(v[i], 22); ret = 1; continue; }
		trapped &= ~(1 << k); caught &= ~(1 << k); deaf &= ~(1 << k); if (t && !*t) deaf |= 1 << k; if (k) sys(NR_sigaction, k, t && !*t ? none : zero, 0, 8);
		if (t && *t) memcpy(traps + 256 * k, t, strlen(t) + 1), trapped |= 1 << k;
	}
	set[0] = listens() | (trapped ? 1 << 16 : 0) | (interactive ? 7 << 19 : 0); sys(NR_sigprocmask, 2, set, 0, 8); return ret;
}
static void spring(int k)	/* runs its text; $? stays as it was */
{
	char *m = ap; int was = status, b = brk, c = cont, r = ret, i = intr; ap = (char *)(((u32)ap + 3) & ~3u); puts_(traps + 256 * k, 1); put(0); if (over) { over = 0; ap = m; bad("trap: too long"); return; }
	brk = cont = ret = intr = 0; within(m + (-(u32)m & 3)); ap = m; if (!exiting) status = was, brk = b, cont = c, ret = r, intr = i;
}
static void answer(void) { int k; for (k = 1; k < 16; k++) if (caught >> k & 1) caught &= ~(1 << k), spring(k); }
static int bye(void)			/* the shell ends: trap .. EXIT */
{ if (trapped & 1) { trapped &= ~1; exiting = brk = ret = intr = over = 0; ap = arena; aend = arena + ARENA; spring(0); flush(); } return status; }
static int getopts(char **v, int n)	/* getopts LETTERS NAME: the next option of $1.. */
{
	static u8 at; char *m = ap; const char *q = getvar("OPTIND", 6), *w, *s; int i = q ? num(q, NULL) : 1, c, ret = 0; if (n < 3) { bad("usage: while getopts ab:c NAME; do case $NAME in .."); return 2; }
	char **a_ = n > 3 ? v + 2 : pos; int max = n > 3 ? n - 2 : npos;	/* the words may be given behind the name */
	if (i < 1) i = 1; w = i < max ? a_[i] : NULL; if (!q || i == 1) if (at && (!w || at >= strlen(w))) at = 0;
	if (!at) { if (!w || *w != '-' || !w[1]) ret = 1; else if (!strcmp(w, "--")) ret = 1, i++; else at = 1; }
	c = '?'; if (!ret) {
		c = w[at++]; s = c == ':' ? NULL : strchr(v[1], c); if (!w[at]) i++;
		if (s && s[1] == ':') { const char *a = w[at] ? w + at : i < max ? a_[i] : NULL; if (w[at] || a) i++; at = 0; if (!a) { if (v[1][0] != ':') bad("getopts: an option needs a value"); s = NULL; c = v[1][0] == ':' ? ':' : '?'; } else puts_("OPTARG=", 1), puts_(a, 1), put(0), setvar(m), ap = m; }
		else { if (!w[at]) at = 0; if (!s) { if (v[1][0] != ':') { char x[2] = { c, 0 }; fail(x, 22); } c = '?'; } else setvar("OPTARG"); }
	}
	puts_("OPTIND=", 1); putn(i); put(0); setvar(m); ap = m; puts_(v[2], 1); put('='); put(c); put(0); setvar(m); ap = m; return ret;
}
static void __attribute__((noinline)) builtin(struct cmd *c, int k)
{
	const char *q, *n = c->argv[0]; char **v = c->argv; int i, r, a = c->argc; u32 l_;
	if (k >= APPLET) { k -= APPLET; me = n; status = k < 2 ? k : k == 2 ? echo_main(a, v) : k == 3 ? printf_main(a, v) : test_main(a, v); me = "sh"; return; }
	switch (k) {
	case 0: status = cd(a > 1 ? v[1] : getvar("HOME", 4)); break;
	case 1: { char *d = ap; put(0); if (sys(NR_getcwd, d, aend - d) > 0) pf("%s\n", d); ap = d; status = 0; break; }
	case 22: case 2: exiting = 1; if (a > 1) status = num(v[1], NULL) & 255; break;
	case 30: case 31: case 32: case 20: case 3: for (i = 1; i < a; i++) if (strchr(v[i], '=')) setvar(v[i]); if (a < 2) print_sorted(); status = 0; break;
	case 4:
		if (a < 2) { print_sorted(); status = 0; break; }
		for (i = 1; i < a && (v[i][0] == '-' || v[i][0] == '+') && strcmp(v[i], "--"); i++) { r = v[i][0] == '-'; if (strchr(v[i], 'e')) opt_e = r; if (strchr(v[i], 'x')) opt_x = r; }
		if (i < a) {		/* new $1.. in a page of their own */
			char *g = page(), *s = g + 4 * (a + 1), **w = (char **)g; int m = 1; static char *old; if (!g) { status = fail("set", 12); break; }
			if (!strcmp(v[i], "--")) i++;
			w[0] = npos ? pos[0] : "sh"; for (; i < a; i++) { u32 l = strlen(v[i]) + 1; if (s + l > g + PAGE) break; memcpy(s, v[i], l); w[m++] = s; s += l; }
			pos = w; npos = m; if (old) sys(NR_munmap, old, PAGE); old = g;
		}
		status = 0; break;
	case 24: case 5: for (i = 1; i < a; i++) if (v[i][0] != '-') { if (k == 24 || function(v[i])) define(v[i], strlen(v[i]), NULL, 0); else setvar(v[i]); } status = 0; break;
	case 23:			/* alias A='B C' is the function A() { B C "$@"; } */
		for (status = 0, i = 1; i < a; i++) {
			char *m = ap, *e = strchr(v[i], '='); u32 l; if (!e) continue;
			l = e++ - v[i]; puts_("{ ", 1); if (!strncmp(e, v[i], l) && !isname(e[l])) puts_("command ", 1); puts_(e, 1); puts_(" \"$@\"\n}", 1); put(0); if (over) over = 0, status = bad("alias: too long"); else define(v[i], l, m, strlen(m)); ap = m;
		}
		if (a < 2) for (l_ = 0; l_ < nfuncs; ) { const char *b = funcs + l_ + strlen(funcs + l_) + 1; pf("%s() %s\n", funcs + l_, b); l_ = b + strlen(b) + 1 - funcs; }
		break;
	case 6: idle = 1; if (a > 1) for (i = 1; i < a && !caught; i++) await(v[i][0] == '%' && (r = which(v[i])) >= 0 ? jobs[r].pg : (int)num(v[i], NULL)); else { while ((r = sys(NR_wait4, -1, 0, 1, 0)) >= 0 && !pending() && !caught && !exiting) if (!r) nap(50); if (!exiting) status = 0; } idle = 0; break;
	case 7: status = 0; break;
	case 8: case 9: { char **op = pos; int on = npos; if (a < 2) { status = fail(n, 22); break; } if (a > 2) pos = v + 1, npos = a - 1; if ((i = source(v[1])) < 0) status = fail(v[1], i); ret = 0; pos = op; npos = on; break; }
	case 10: status = read_builtin(c); break;
	case 11: r = a > 1 ? num(v[1], NULL) : 1; if (r >= npos) { status = 1; if (npos) npos = 1; break; } { char *z = pos[0]; pos += r; npos -= r; if (pos[0] != z) pos[0] = z; } status = 0; break;
	case 12: case 13: brk = a > 1 ? num(v[1], NULL) : 1; cont = k == 13; status = 0; break;
	case 14: ret = 1; if (a > 1) status = num(v[1], NULL) & 255; break;
	case 15: { char *m = ap; for (i = 1; i < a; i++) { if (i > 1) put(' '); puts_(v[i], 1); } put(0); if (over) { over = 0; status = bad("eval: too long"); } else within(m); ap = m; break; }
	case 16: if (a > 1) { memmove(v, v + 1, 4 * a); c->argc--; memset(&c->r, 0, sizeof c->r); spawn(c, 0, 1, 0, 1); } break;
	case 18: if (a > 1 && strcmp(v[1], "-v") && strcmp(v[1], "-V")) { memmove(v, v + 1, 4 * a); c->argc--; memset(&c->r, 0, sizeof c->r); if ((r = own(v[0])) >= 0) { builtin(c, r); break; } grp = 0; r = spawn(c, 0, 1, 0, 0); if (r > 0) await(r); if (halted) pf("\n[%d]  Stopped  %s\n", job(v[0], 1), v[0]), halted = 0; front(mypg); break; } /* fall through */
	case 17: status = k == 18 ? type(v + 2, a > 2 ? a - 2 : 0, 0) : type(v + 1, a - 1, 1); break;
	case 19: if (a > 1 && !strcmp(v[1], "-c")) { nhist = 0; histnew = 1; } else { u32 x, l = 1; for (x = 0; x < nhist; x += strlen(hist + x) + 1) pf("%5u  %s\n", l++, hist + x); } status = 0; break;
	case 25: joblist(1); status = 0; break;
	case 26: case 27: {
		if ((i = which(v[1])) < 0) { status = bad("no such job"); break; }
		pf("%s\n", jobs[i].name); flush(); r = jobs[i].pg; jobs[i].stopped = 0; if (k == 26) front(r); sys(NR_kill, -r, 18); status = 0; if (k == 27) break;
		while (await(-r), !halted && sys(NR_kill, -r, 0) >= 0) ;
		if (halted) halted = 0, jobs[i].stopped = 1, pf("\n[%d]  Stopped  %s\n", i + 1, jobs[i].name); else jobs[i].pg = 0;
		front(mypg); break; }
	case 28: status = trap(v + 1, a - 1); break;
	case 29: for (status = 1, i = 1; i < a; i++) { ex = v[i]; status = !expr(0); exsp(); if (*ex && !intr) bad("let: cannot understand this"), intr = 1; if (intr) status = 1; } break;
	case 33: ps("unlimited\n"); status = 0; break;
	case 34: status = bad("disown: a program stays after you have left when it was started with nohup, or in a session, see man session"); break;
	case 35: status = getopts(v, a); break;
	case 21: if (a > 1) { u32 m = 0; for (q = v[1]; *q >= '0' && *q <= '7'; q++) m = m * 8 + *q - '0'; sys(60, m); } else { r = sys(60, 0); sys(60, r); pf("%04o\n", r); } status = 0; break;
	}
}
/* Runs what the shell does itself, with other files for a while: k is the number of a builtin, body a
 * function's text, top a loop or an if. */
static void inside(struct cmd *c, int k, const char *body, const char *top, int in, int out)
{
	int old[6], red = redirected(&c->r) || in || out, here = c->r.here, i; const char *o = p, *hn = hd_nl, *he = hd_end; char *m = ap;
	if (red) {
		save(&c->r, old);
		if (in) sys(NR_dup2, in, 0), sys(NR_close, in);
		if (out) sys(NR_dup2, out, 1), sys(NR_close, out);
		if (apply(&c->r)) { status = 1; goto end; }
	}
	if (top) { p = top; compound(1); p = o; ap = m; hd_nl = hn; hd_end = he; }
	else if (body) call(body, c);
	else builtin(c, k);
end:	if (red) back(old); else flush();
	if (here) sys(NR_close, here);
	c->r.here = 0;
}
static void __attribute__((noinline)) postponed(struct cmd *c, char **late, int n, int out)
{
	u32 set[2] = { 1 << 12, 0 }; struct ts z = { 0, 0 }; const char *f;
	memcpy(c->argv, late, 4 * (n + 1)); c->argc = n; memset(&c->r, 0, sizeof c->r); f = function(c->argv[0]);
	sys(NR_sigprocmask, 0, set, 0, 8); held = 1; inside(c, f ? -1 : own(c->argv[0]), f, NULL, 0, out); held = 0;	/* no SIGPIPE */
	while (sys(NR_sigtimedwait, set, 0, &z, 8) > 0) ;
	sys(NR_sigprocmask, 1, set, 0, 8);
}
static int __attribute__((noinline)) early(char **v, int out)	/* echo, printf, test as a program after all */
{
	char b[16] = "/bin/"; int pid; memcpy(b + 5, v[0], strlen(v[0]) + 1); flush();
	if (!(pid = vfork())) { u32 none[2] = { 0, 0 }; sys(NR_sigprocmask, 2, none, 0, 8); sys(NR_dup2, out, 1); sys(NR_execve, b, v, env_); sys(NR_exit, 126); }
	return pid;
}
static void __attribute__((noinline)) only_vars(struct cmd *c, int k, int was, const char *text)	/* only A=1, or only >FILE */
{
	int old[6], i, bad_; for (i = 0; i < k; i++) setvar(c->argv[i]);
	if (redirected(&c->r)) { bad_ = keep(&c->r, old) ? 1 : 0; back(old); status = bad_; } else if (status == was && !strstr(text, "$(") && !strchr(text, '`')) status = 0;
}
static int __attribute__((noinline)) pipeline(int run)
{
	static char *words[NARG + 1]; static struct cmd c; int in = 0, fd[2], pids[8], n = 0, i, k, bg = 0, pid, cnt = 0, not = 0, first = 0, was; const char *q; char *mark = ap, **late = NULL; int nlate = 0;
	char nm[19]; nm[0] = 0; grp = 0; c.argv = words; c.max = NARG;
	while (eat("!")) not ^= 1;
	q = p;
	if (run && (q < whole.from || q >= whole.to)) {	/* walk to the end first: is it in the background? */
		const char *hn = hd_nl, *he = hd_end; if (pipeline(0) < 0) return -1;
		bg = *p == '&' && p[1] != '&'; p = q; hd_nl = hn; hd_end = he;
	}
	for (;;) {
		int piped, own_; char *cu, cc; const char *f, *top;
		skip = !run; over = 0; was = status;
		if ((i = simple(&c))) { done(&c.r); if (i == -2) return -1; blanks(); if (!*p && cnt) more = 1; return syntax(); }
		cu = cut; cc = cutc; top = ctop; blanks();
		piped = *p == '|' && p[1] != '|';
		if (piped) p++, space();
		if (run && (over || intr)) { if (over) bad("too long; one by one works: for f in ..; do ..; done"), status = 1, intr = 1; done(&c.r); over = 0; ap = mark; return -1; }
		if (!run || STOP) goto next;
		for (k = 0; k < c.argc && !cu && isassign(c.argv[k]); k++) ;
		if (opt_x && !cu) { flush(); ofd = 2; pc('+'); for (i = 0; i < c.argc; i++) pc(' '), ps(c.argv[i]); pc('\n'); flush(); ofd = 1; }
		if (k == c.argc && !cu) {	/* only A=1, or only >FILE */
			if (!piped && !in && !bg) only_vars(&c, k, was, q);
			goto next;
		}
		f = cu ? NULL : function(c.argv[k]); own_ = cu || f ? -1 : own(c.argv[k]);
		if (k) {	/* A=1 CMD: for a program it is `env A=1 CMD` */
			if (f || (own_ >= 0 && own_ < APPLET)) { for (i = 0; i < k; i++) setvar(c.argv[i]); memmove(c.argv, c.argv + k, 4 * (c.argc - k + 1)); c.argc -= k; }
			else if (c.argc < c.max) { memmove(c.argv + 1, c.argv, 4 * (c.argc + 1)); c.argv[0] = "env"; c.argc++; own_ = -1; }
		}
		if (own_ == 16 && !piped && !in && !bg && redirected(&c.r)) { flush(); if (apply(&c.r)) status = 1; done(&c.r); memset(&c.r, 0, sizeof c.r); }	/* exec >FILE */
		if ((f || own_ >= 0 || top) && !piped && !bg && (!late || (own(late[0]) >= APPLET && !function(late[0])))) {
			if (late) { if ((i = early(late, first)) > 0) pids[n++] = i; sys(NR_close, first); late = NULL; }	/* two cannot take turns here */
			cnt++; inside(&c, own_, f, top, in, 0); in = 0; goto next; }
		if (piped && (i = sys(NR_pipe2, fd, 02000000)) < 0) { fail("pipe", i); break; }
		if ((f || own_ >= 0) && !cnt && piped && !bg && !redirected(&c.r)) {	/* the first one runs last, when its readers are there */
			ap = (char *)(((u32)ap + 3) & ~3u); late = (char **)ap; nlate = c.argc; ap += 4 * (c.argc + 1); if (ap >= aend) { over = 1; ap = mark; goto next; }
			memcpy(late, c.argv, 4 * (c.argc + 1)); mark = ap; first = fd[1]; in = fd[0]; cnt++; goto next;
		}
		if (f) {			/* a function between others: `sh -c 'NAME "$@"'` */
			char *t = ap; int m = c.argc; puts_(c.argv[0], 1); puts_(" \"$@\"", 1); put(0); ap = (char *)(((u32)ap + 3) & ~3u);
			if (m > c.max - 6 || !nfuncs) { over = 1; goto next; }
			memmove(c.argv + 5, c.argv, 4 * (m + 1)); c.argv[0] = "sh"; c.argv[1] = "-F"; c.argv[2] = funcs; c.argv[3] = "-c"; c.argv[4] = t; c.argc = m + 5;
		}
		cnt++; { char *g = cu ? copied(&c, cu) : NULL; if (cu && !g) *cu = 0;
		if (cu || f) onestring(1);
		pid = n < 8 ? spawn(&c, in, piped ? fd[1] : 1, bg, cmode && !trapped && !piped && !in && !bg && !*p && !cu && !f && !not && !incond) : -1;
		if (cu || f) onestring(0);
		if (g) sys(NR_munmap, g, PAGE); else if (cu) *cu = cc; }
		if (in) sys(NR_close, in);
		if (piped) sys(NR_close, fd[1]), in = fd[0]; else in = 0;
		if (pid > 0) { pids[n++] = pid; if (!nm[0]) { for (i = 0; i < 18 && c.argv[0][i]; i++) nm[i] = c.argv[0][i]; nm[i] = 0; } }
		else if (!piped) { for (i = 0; i < n; i++) sys(NR_kill, pids[i], 15); }
next:		done(&c.r); ap = mark;
		if (!piped) break;
	}
	if (in) sys(NR_close, in);
	was = status;
	if (late) { postponed(&c, late, nlate, first); status = was; ap = mark; }
	if (bg) { if (n) lastbg = pids[n - 1]; if (n && mypg) pf("[%d] %d\n", job(nm, 0), pids[n - 1]), flush(); if (run) status = 0; }
	else { for (i = 0; i < n; i++) await(pids[i]); if (n && !pids[0]) status = was; if (n) front(mypg); if (halted) halted = 0, pf("\n[%d]  Stopped  %s\n", job(nm, 1), nm); }
	if (run && not) status = !status;
	return 0;
}
static const char *const s_then[] = { "then", 0 }, *const s_fi[] = { "else", "elif", "fi", 0 }, *const s_esac[] = { ";;", "esac", 0 },
	*const s_do[] = { "do", 0 }, *const s_done[] = { "done", 0 }, *const s_brace[] = { "}", 0 };
static int cond(int run)		/* body of if, after "if"/"elif" */
{
	int k, taken;
	incond++; k = list(run, s_then); incond--; if (k < 0) return -1;
	taken = run && !status && !STOP;
	if ((k = list(taken, s_fi)) < 0) return -1;
	if (k == 0) return list(run && !taken && !STOP, (const char *const[]){ "fi", 0 });
	if (k == 1) return cond(run && !taken && !STOP);
	if (run && !taken && !STOP) status = 0;
	return 0;
}
/* After a round of a loop: 1 when it is over. */
static int leave(void) { if (pending() || exiting || ret) return 1; if (brk) { if (--brk || !cont) return 1; cont = 0; } return 0; }
static int __attribute__((noinline)) loop_case(int run)
{
	char *mark = ap, *w = word(); int k, hit = 0, old = skip; if (!w || (space(), !eat("in"))) { if (!*p) more = 1; return syntax(); }
	plain(w);
	for (;;) {
		int now = 0; space(); if (eat("esac")) break;
		if (*p == '(') p++;
		for (;;) { char *m = ap, *t; skip = old || !run || hit; t = word(); skip = old; if (!t) { if (!*p) more = 1; return syntax(); } if (fits(t, w)) now = 1; ap = m; blanks(); if (*p != '|') break; p++; }
		if (*p != ')') { if (!*p) more = 1; return syntax(); }
		p++; if (hit) now = 0;
		if (run && now) status = 0;
		if ((k = list(run && now && !STOP, s_esac)) < 0) return -1;
		hit |= now; if (k == 1) break;
	}
	if (run && !hit) status = 0;
	ap = mark; return 0;
}
/* All items of a for list, in a page of their own; those that begin with \4 are none. */
static char *__attribute__((noinline)) items(const char *words, char **end)
{
	char *b = page(), *w, *s, *g, *a = ap, *old = aend;
	if (!b) { status = fail("sh", 12); return NULL; }
	skip = 0; ap = b; aend = b + PAGE; p = words; over = 0;
	while (mayform = 1, (w = word())) {
		if (many) { if (npos < 2 && !*w) *w = 4; for (g = w; (g = strchr(g, 5)); ) *g++ = 0; }
		else if (split) { for (s = w; (g = field(&s)); ) ; for (s = ap - 1; s-- > w; ) if (!s[0] && !s[1]) s[0] = 4; }
		else if (glob) { for (g = NULL; (g = expand(w, g)); ) ; *w = 4; }
		else if (!*w && p[-1] != '"' && p[-1] != '\'') *w = 4;
	}
	*end = ap; aend = old; ap = a;
	if (over) bad("the list is too long"), over = 0, status = 1, *end = b; else status = 0;
	return b;
}
static int figure(const char *s, int end) { char *m = ap; int v = 1; p = s; ex = formula(end); put(0); exsp(); if (*ex) { v = expr(0); exsp(); if (*ex && !intr) bad("for: cannot understand this"), intr = 1; } ap = m; return v; }
static int __attribute__((noinline)) loop_c(int run)	/* for ((A; B; C)) */
{
	char *mark = ap; const char *a[3], *top, *end; int i, old = skip;
	for (p += 2, skip = 1, i = 0; i < 3; i++) { a[i] = p; formula(i < 2 ? ';' : ')'); ap = mark; if (*p != (i < 2 ? ';' : ')')) { skip = old; if (!*p) more = 1; return syntax(); } p++; }
	skip = old; if (*p++ != ')') return syntax(); space(); if (!eat("do")) { if (!*p) more = 1; return syntax(); }
	top = p; if (list(0, s_done) < 0) return -1; end = p;
	if (run && !STOP) for (figure(a[0], ';'), status = 0; !STOP && figure(a[1], ';') && !STOP; figure(a[2], ')')) { p = top; list(1, s_done); if (leave()) break; }
	p = end; ap = mark; return 0;
}
static int __attribute__((noinline)) loop_for(int run)
{
	char *mark = ap, *v, *b, *s, *z; const char *words, *top, *end; u32 l;
	blanks(); if (*p == '(' && p[1] == '(') return loop_c(run); v = word();
	if (!v) { if (!*p) more = 1; return syntax(); }
	l = strlen(v); space();
	if (eat("in")) { int i = skip; words = p; skip = 1; while (word()) ap = v + l + 1; skip = i; space(); } else words = "\"$@\"";
	if (!eat("do")) { if (!*p) more = 1; return syntax(); }
	top = p;
	if (list(0, s_done) < 0) return -1;
	end = p;
	if (run && !STOP && (b = items(words, &z))) {
		for (s = b; s < z; s += strlen(s) + 1) {
			if (*s == 4) continue;
			ap = v + l; *ap++ = '='; plain(s); puts_(s, 1);
			put(0); setvar(v); v[l] = 0; p = top; ap = v + l + 1; over = 0;
			list(1, s_done); if (leave()) break;
		}
		sys(NR_munmap, b, PAGE);
	}
	p = end; ap = mark; return 0;
}
static int compound(int run)
{
	const char *top; int k;
	if (run && (char *)&top < low) { bad("nested too deeply"); intr = 1; status = 1; return -1; }
	if (eat("if")) return cond(run);
	if (eat("{")) return list(run, s_brace);
	if (eat("case")) return loop_case(run);
	if (eat("for")) return loop_for(run);
	if ((k = eat("while")) || eat("until")) {
		int last = 0;
		for (top = p; ; p = top) {
			int go;
			incond++; go = list(run, s_do); incond--; if (go < 0) return -1;
			go = run && (k ? !status : status != 0) && !STOP;
			if (list(go, s_done) < 0) return -1;
			if (go) last = status;
			if (!go || leave()) { if (run && !intr && !exiting && !ret) status = last; return 0; }
		}
	}
	return 0;
}
static int __attribute__((noinline)) redirected_block(int run, const char *top, const char *after)
{
	int r, old[6], o = skip, h; struct redir c; char *mark = ap; const char *q, *hn, *he;
	p = after; memset(&c, 0, sizeof c); skip = 1; while ((r = redir(&c)) > 0) ;
	skip = o; ap = mark; if (r < 0) return syntax();
	if ((*p == '|' || *p == '&') && p[1] != *p) { if (run) p = top; else p = after; return run ? pipeline(1) : (p = top, pipeline(0)); }
	if (!run) return 0;
	q = p; hn = hd_nl; he = hd_end; p = after; skip = 0; memset(&c, 0, sizeof c); while (redir(&c) > 0) ;
	h = keep(&c, old); r = 0; if (h) status = 1; else { p = top; r = compound(1); }
	back(old); done(&c); if (r >= 0) p = q;
	hd_nl = hn; hd_end = he; ap = mark; return r;
}
static const char *header(const char **name, u32 *l)	/* NAME() or function NAME: what is behind it, or NULL */
{ const char *q = p, *s; int f = peek("function"); if (f) for (q += 8; *q == ' '; q++) ; for (s = q; isname(*q) || *q == '-'; q++) ; *name = s; *l = q - s; return q == s ? NULL : q[0] == '(' && q[1] == ')' ? q + 2 : f ? q : NULL; }
static int __attribute__((noinline)) block(int run)		/* a function's definition, a loop, an if, .. */
{
	const char *top, *q; char *mark = ap;
	blanks(); top = p; { u32 l; if ((q = header(&top, &l))) {	/* NAME() { .. } */
		p = q; space(); q = p; if (!iscompound()) { if (!*p) more = 1; return syntax(); }
		if (compound(0) < 0) return -1;
		ap = mark; if (run) define(top, l, q, p - q);
		return 0;
	} }
	if (compound(0) < 0) return -1;
	ap = mark; blanks();
	if (*p && (strchr("<>", *p) || (*p >= '0' && *p <= '9' && (p[1] == '>' || p[1] == '<')) || ((*p == '&' || *p == '|') && p[1] != *p))) return redirected_block(run, top, p);
	if (!run) return 0;
	q = p; p = top; { __typeof__(whole) was = whole; int k; known(top, q); k = compound(1); whole = was; if (k < 0) return -1; }
	p = q; ap = mark; return 0;
}
static int command_(int run)
{
	const char *q; u32 l; blanks();
	if (header(&q, &l) || iscompound()) return block(run);
	return pipeline(run);
}
/* Runs commands up to a stop word; returns its index, -1 on error. */
static int list(int run, const char *const *stop)
{
	int i;
	for (;;) {
		space();
		if (!*p) { if (stop) { more = 1; intr = 1; return -1; } return 0; }
		for (i = 0; stop && stop[i]; i++) if (peek(stop[i])) { p += strlen(stop[i]); return i; }
		{
			int go = run && !STOP, was;
			for (;;) {
				const char *o = p; char *m = ap; was = go;
				if (go && !incond && opt_e) {	/* a failure before && or || does not count */
					const char *hn = hd_nl, *he = hd_end; if (command_(0) < 0) return -1;
					blanks(); i = (*p == '&' || *p == '|') && p[1] == *p; p = o; ap = m; hd_nl = hn; hd_end = he;
				} else i = 1;
				if (command_(go) < 0) return -1;
				blanks(); if (trapped && go) { pending(); if (caught) answer(); }
				if (!i && was && status && *o != '!') exiting = 1;
				if (*p == '&' && p[1] == '&') { p += 2; space(); go = run && !STOP && !status; }
				else if (*p == '|' && p[1] == '|') { p += 2; space(); go = run && !STOP && status; }
				else break;
				if (!*p) { more = 1; intr = 1; return -1; }
			}
		}
		if (*p == '&') p++;
		else if (*p == ';' && p[1] == ';') { for (i = 0; stop && stop[i]; i++) if (stop[i][0] == ';') break; if (!stop || !stop[i]) return syntax(); }
		else if (*p && *p != '\n' && *p != ';' && *p != '#') { for (i = 0; stop && stop[i]; i++) if (!isalpha_(stop[i][0]) && peek(stop[i])) break; if (!stop || !stop[i]) return syntax(); }
	}
}
static void begin(const char *src) { if (fback) sys(NR_munmap, forms, PAGE), fback = NULL; more = intr = brk = cont = ret = over = 0; hd_nl = NULL; ap = arena; aend = arena + ARENA; p = src; }
static int complete(const char *src)	/* 1 when no more input is needed */
{ int m; begin(src); dry = 1; list(0, NULL); dry = 0; m = more; more = intr = 0; return !m; }
static void run_(const char *src) { begin(src); list(1, NULL); if (more) more = 0, syntax(); brk = ret = intr = 0; flush(); }

/* ---- line editor ---- */
static u8 ahead;			/* a key that was read too early */
static u32 cols, slid; static int plen;	/* width of the screen and of the prompt; how far a long line is moved to the left */
static int key(void)			/* 256 + the letter for arrows and such */
{
	u8 c; if (ahead) { c = ahead; ahead = 0; return c; }
	if (sys(NR_read, 0, &c, 1) != 1) return -1;
	if (c != 27) return c;
	if (sys(NR_read, 0, &c, 1) != 1) return -1;
	if (c != '[' && c != 'O') return 512 + c;	/* Alt */
	if (sys(NR_read, 0, &c, 1) != 1) return -1;
	if (c >= '0' && c <= '9') { u8 d = c; while (sys(NR_read, 0, &d, 1) == 1 && d != '~' && (d | 32) < 'a') ; if (d != '~') return 256 + d; return 256 + (c == '3' ? 'X' : c == '1' || c == '7' ? 'H' : c == '4' || c == '8' ? 'F' : 'Z'); }
	return 256 + c;
}
static u32 chars(const char *b, u32 a, u32 z) { u32 n = 0; for (; a < z; a++) n += (b[a] & 0xc0) != 0x80; return n; }
static void draw(const char *pr, const char *b, u32 n, u32 cur)	/* a long line slides sideways */
{
	u32 off = 0, i, x = 0, room = cols > (u32)plen + 12 ? cols - plen - 1 : 11;
	while (chars(b, off, cur) > room) for (i = 0; i < room / 2 && off < cur; i++) do off++; while ((b[off] & 0xc0) == 0x80);
	slid = off; pf("\r%s", pr); for (i = off; i < n; i++) { if ((b[i] & 0xc0) != 0x80 && x++ >= room) break; pc(b[i]); }
	pf("\033[K\r\033[%uC", plen + chars(b, off, cur)); flush();
}
/* The words that a command understands (wifi scan, join..), taken from its help text, and the names of variables. */
static u32 subtab(char *b, u32 n, u32 max, u32 at, u32 s, int again)
{
	char cmd[16], best[32]; u32 k, l, m = n - s, bl = 0; int hits = 0, pass, i, var = b[s] == '$'; const struct applet *a = NULL; const char *h, *w;
	for (k = 0; k < 15 && at + k < n && b[at + k] != ' '; k++) cmd[k] = b[at + k]; cmd[k] = 0;
	if (!var && !(a = command(cmd))) return 0;
	for (pass = 0; pass < 1 + again; pass++) {
		if (var) for (i = 0; env_[i]; i++) { for (l = 0; env_[i][l] != '='; l++) ; if (l > 30 || l < m - 1 || strncmp(env_[i], b + s + 1, m - 1)) continue; if (pass) { ps("\r\n$"); for (k = 0; k < l; k++) pc(env_[i][k]); continue; } if (!hits++) memcpy(best + 1, env_[i], l), best[0] = '$', bl = l + 1; else for (k = 1; k < bl; k++) if (k > l || best[k] != env_[i][k - 1]) bl = k; }
		else for (h = helptext(a, &w); h < w - 1; h += l + !l) {
			for (l = 0; (h[l] >= 'a' && h[l] <= 'z') || (h[l] == '-' && l); l++) ;
			if (l < 2 || (h[l] != ' ' && h[l] != ']' && h[l] != '|') || (h > helptext(a, &w) && h[-1] != ' ' && h[-1] != '[')) { while (h + l < w - 1 && h[l] != ' ' && h[l] != '[' && h[l] != '|') l++; continue; }
			if (l < m || l > 30 || strncmp(h, b + s, m)) continue;
			if (pass) { ps(hits ? "\r\n" : "  "); hits = 0; for (k = 0; k < l; k++) pc(h[k]); continue; }
			if (!hits++) memcpy(best, h, l), bl = l; else for (k = 0; k < bl; k++) if (k >= l || best[k] != h[k]) bl = k;
		}
		if (!hits && !pass) return 0;
		if (pass) ps("\r\n");
	}
	if (hits > 1 && again) return n;
	if (hits == 1 && bl < 31 && !again) best[bl++] = ' ';
	if (again) return n;
	for (k = m; k < bl && n < max - 1; k++) b[n++] = best[k];
	return n;
}
/* Completes the last word. The second time, or when it leads nowhere, shows what there is. */
static u32 tab(char *b, u32 n, u32 max, int again)
{
	char *const d = arena; char dir[96], best[64]; u32 s = n, sl, k, bl = 0, x = 0, wide = 0; int fd, hits = 0, first, pass, dirs = 0; long r, o; const char *path = NULL;
	while (s && !strchr(" |;&<>=", b[s - 1])) s--;
	for (k = s; k && b[k - 1] == ' '; k--) ;
	first = !k || strchr("|;&", b[k - 1]);
	if (!first) {	/* the command in front of it */
		u32 at = k, l, r; for (; at && !strchr("|;&", b[at - 1]); at--) ; while (b[at] == ' ') at++;
		for (l = at; b[l] != ' '; l++) ;
		first = l == k && (!strncmp(b + at, "sudo ", 5) || !strncmp(b + at, "man ", 4) || !strncmp(b + at, "which ", 6) || !strncmp(b + at, "watch ", 6) || !strncmp(b + at, "time ", 5) || !strncmp(b + at, "nohup ", 6));
		dirs = !strncmp(b + at, "cd ", 3) || !strncmp(b + at, "rmdir ", 6);
		if (!first && (b[s] == '$' || (!strchr(b + s, '/') && b[k] == ' ')) && (r = subtab(b, n, max, at, s, again))) return r;
	}
	for (sl = n; sl > s && b[sl - 1] != '/'; sl--) ;
	for (pass = 0; pass < 1 + again; pass++) {
		if (pass && hits < 2) break;
		if (pass) { pf("\r\n"); if (!wide || wide > cols - 2) wide = cols - 2; wide += 2; }
		path = first && sl == s ? getvar("PATH", 4) : NULL;
		do {
			if (sl > s) { const char *h = b[s] == '~' ? getvar("HOME", 4) : NULL; u32 hl = h ? strlen(h) : 0; if (sl - s + hl >= sizeof dir) return n; memcpy(dir, h, hl); memcpy(dir + hl, b + s + !!h, sl - s - !!h); dir[hl + sl - s - !!h] = 0; }
			else if (path && *path) { for (k = 0; path[k] && path[k] != ':' && k < 90; k++) dir[k] = path[k]; dir[k] = 0; path += k + (path[k] == ':'); }
			else memcpy(dir, ".", 2);
			if (pass) {		/* in order this time */
				char pat[NAMELEN] = "", nm[NAMELEN] = ""; u32 m = n - sl; if (m > NAMELEN - 2) return n;
				memcpy(pat, b + sl, m); pat[m] = 1; pat[m + 1] = 0;
				while (nextname(dir, pat, nm, nm) > 0) { ps(nm); if ((x += wide) + wide > cols) ps("\r\n"), x = 0; else for (k = strlen(nm); k < wide; k++) pc(' '); }
				continue;
			}
			if ((fd = sys(NR_open, dir, 0, 0)) < 0) continue;
			while ((r = sys(NR_getdents64, fd, d, 512)) > 0)
				for (o = 0; o < r; ) {
					struct dirent64 *e = (void *)(d + o); u32 l = strlen(e->name); o += e->reclen;
					if ((dirs && e->type != 4 && e->type != 10) || (e->name[0] == '.' && b[sl] != '.') || l >= sizeof best - 1 || strncmp(e->name, b + sl, n - sl) || l < n - sl || (e->name[0] == '.' && (!e->name[1] || (e->name[1] == '.' && !e->name[2])))) continue;
					if (l > wide) wide = l;
					if (!hits++) { memcpy(best, e->name, l + 1); bl = l; { char t[164]; struct stat64 st; u32 m = strlen(dir); memcpy(t, dir, m); t[m] = '/'; memcpy(t + m + 1, best, l + 1); best[bl++] = sys(NR_stat64, t, &st) >= 0 && ISDIR(st.mode) ? '/' : ' '; } }
					else for (k = 0; k < bl; k++) if (k >= l || best[k] != e->name[k]) bl = k;
				}
			sys(NR_close, fd);
		} while (path && *path);
		if (pass && x) ps("\r\n");
	}
	if (hits > 1 && bl > n - sl && again) bl = n - sl;
	for (k = n - sl; hits && k < bl && n < max - 1; k++) b[n++] = best[k];
	return n;
}
static u32 older(u32 h) { if (!h) return 0; for (h--; h && hist[h - 1]; h--) ; return h; }
static u32 newer(u32 h) { return h < nhist ? h + strlen(hist + h) + 1 : h; }
static void remember(const char *l)
{
	u32 n = strlen(l) + 1, k; if (!hist || n < 2 || n > 1000 || *l == ' ') return;
	if (nhist && !strcmp(hist + older(nhist), l)) return;
	for (k = 0; nhist - k + n > PAGE; k = newer(k)) ;
	if (k) memmove(hist, hist + k, nhist - k), nhist -= k;
	memcpy(hist + nhist, l, n); nhist += n; histnew = 1;
}
static u32 search(char *b, u32 max)	/* Ctrl-R: the line found, in b; its length */
{
	char s[32]; u32 n = 0, h = nhist, t; int c; s[0] = 0;
	for (;;) {
		pf("\r(reverse-i-search)`%s': %s\033[K", s, h < nhist ? hist + h : ""); flush();
		c = key();
		if (c == 18 || (c >= 32 && c < 127 && n < 31)) {
			if (c != 18) s[n++] = c, s[n] = 0;
			for (t = c == 18 ? h : newer(h); n && t; ) { t = older(t); if (strstr(hist + t, s)) { h = t; break; } }
		} else if ((c == 127 || c == 8) && n) s[--n] = 0, h = nhist;
		else { if (c == 3 || c == 7 || h == nhist) { b[0] = 0; return 0; } n = strlen(hist + h); if (n >= max) n = max - 1; memcpy(b, hist + h, n); b[n] = 0; return c == '\r' || c == '\n' ? n | 0x10000 : n; }
	}
}
static int __attribute__((noinline)) edit(const char *pr, char *b, u32 max)	/* length, or -1 at EOF, -2 on ^C */
{
	u32 n = 0, cur = 0, h = nhist, nk = 0, a; int c, last = 0; char kill[64];
	cols = width(1); if (!cols) cols = 80;
	{ const char *q; for (plen = 0, q = pr; *q; q++) if (*q == 27) while (*q != 'm') q++; else plen += (*q & 0xc0) != 0x80; }
	draw(pr, b, 0, 0);
	for (;; last = c) {
		if ((c = key()) < 0) return -1;
		if (c == '\r' || c == '\n') { b[n] = 0; if (cur != n) draw(pr, b, n, n); ps("\r\n"); flush(); return n; }
		if (c == 3) { ps("^C\r\n"); return -2; }
		if (c == 4 && !n) { ps(interactive == 2 ? "logout\r\n" : "exit\r\n"); return -1; }
		if ((c == 8 || c == 127) && cur) { a = cur; do cur--; while (cur && (b[cur] & 0xc0) == 0x80); memmove(b + cur, b + a, n - a); n -= a - cur; }
		else if ((c == 256 + 'X' || c == 4) && cur < n) { for (a = cur + 1; a < n && (b[a] & 0xc0) == 0x80; a++) ; memmove(b + cur, b + a, n - a); n -= a - cur; }
		else if ((c == 256 + 'D' || c == 2) && cur) { do cur--; while (cur && (b[cur] & 0xc0) == 0x80); }
		else if ((c == 256 + 'C' || c == 6) && cur < n) { do cur++; while (cur < n && (b[cur] & 0xc0) == 0x80); }
		else if (c == 512 + 'b') { while (cur && b[cur - 1] == ' ') cur--; while (cur && b[cur - 1] != ' ') cur--; }
		else if (c == 512 + 'f') { while (cur < n && b[cur] == ' ') cur++; while (cur < n && b[cur] != ' ') cur++; }
		else if (c == 1 || c == 256 + 'H') cur = 0;
		else if (c == 5 || c == 256 + 'F') cur = n;
		else if (c == 21 || c == 23 || c == 11) {	/* ^U ^W ^K cut, ^Y brings back */
			u32 z = c == 11 ? n : cur; a = c == 11 ? cur : 0;
			if (c == 23) { for (a = cur; a && b[a - 1] == ' '; a--) ; while (a && b[a - 1] != ' ') a--; }
			nk = z - a < sizeof kill ? z - a : 0; memcpy(kill, b + a, nk); memmove(b + a, b + z, n - z); n -= z - a; cur = a;
		}
		else if (c == 25 && n + nk < max) { memmove(b + cur + nk, b + cur, n - cur); memcpy(b + cur, kill, nk); cur += nk; n += nk; }
		else if (c == 12) ps("\033[H\033[2J");
		else if (c == '\t') { if (cur == n) { a = n; b[n] = 0; n = tab(b, n, max, 0); if (n == a && last == '\t') { n = tab(b, n, max, 1); } cur = n; } }
		else if (c == 18) { a = search(b, max); n = cur = a & 0xffff; if (a & 0x10000) { b[n] = 0; draw(pr, b, n, n); ps("\r\n"); flush(); return n; } }
		else if (c == 256 + 'A' || c == 256 + 'B' || c == 16 || c == 14) {
			h = c == 256 + 'A' || c == 16 ? older(h) : newer(h); n = 0;
			if (h < nhist) { n = strlen(hist + h); if (n >= max) n = max - 1; memcpy(b, hist + h, n); }
			cur = n;
		}
		else if (c >= 32 && c < 256 && c != 127 && n < max - 1) {
			memmove(b + cur + 1, b + cur, n - cur); b[cur++] = c; n++;
			if (cur == n && plen + chars(b, slid, n) + 1 < cols) { pc(c); flush(); continue; }
			if (c >= 0xc0) continue;
		} else continue;
		draw(pr, b, n, cur);
	}
}
static void prompt(char *b, u32 max)	/* root@pico:~# */
{
	char *s = ap, *a = aend, d[100]; const char *h = getvar("HOME", 4); u32 l = h ? strlen(h) : 0; long r = sys(NR_getcwd, d, sizeof d); char (*u)[65] = (void *)arena;
	if (r <= 0) d[0] = '?', d[1] = 0;
	sys(NR_uname, u); ap = b; aend = b + max; { const char *n = getvar("USER", 4); puts_("\033[1;32m", 1); puts_(n && *n ? n : "root", 1); put('@'); } { char *n = u[1]; n[24] = 0; puts_(n, 1); } puts_("\033[0m:\033[1;34m", 1);
	if (l > 1 && !strncmp(d, h, l) && (!d[l] || d[l] == '/')) put('~'), puts_(d + l, 1); else puts_(d, 1);
	puts_(sys(201) ? "\033[0m$ " : "\033[0m# ", 1); put(0); ap = s; aend = a;
}
static void history(int save)
{
	char f[80]; const char *h = getvar("HOME", 4); u32 l = h ? strlen(h) : 99, i; int fd; long r;
	if (l > 60 || !hist) return;
	memcpy(f, h, l); memcpy(f + l, "/.sh_history", 13);
	if (save && histnew) { for (i = 0; i < nhist; i++) if (!hist[i]) hist[i] = '\n'; store(f, hist, nhist); }
	if (!save && (fd = sys(NR_open, f, 0, 0)) >= 0) { if ((r = sys(NR_read, fd, hist, PAGE - 1)) > 0) { nhist = r; if (hist[r - 1] != '\n') hist[nhist++] = '\n'; for (i = 0; i < nhist; i++) if (hist[i] == '\n') hist[i] = 0; } sys(NR_close, fd); }
}
static void __attribute__((noinline)) interact(void)
{
	char pr[128]; int r, pid, dead; u32 n = 0;
	if (tty && (hist = page())) history(0);
	for (;;) {
		while ((pid = sys(NR_wait4, -1, &dead, 1, 0)) > 0) ;
		if (mypg) joblist(0);	/* background programs that have ended */
		if (!n && tty) { u32 i = width(1); prompt(pr, sizeof pr); if (!i) i = 80; while (i--) pc(' '); pc('\r'); }	/* output without a newline at its end stays: the prompt moves to the next line */
		if (tty) { on_tty(1); r = edit(n ? "> " : pr, line + n, LINE - 1 - n); on_tty(0); flush(); }
		else { for (r = 0; r + n < LINE - 2; r++) { u8 c; if (sys(NR_read, 0, &c, 1) != 1) { if (!r) r = -1; break; } if (c == '\n') break; line[n + r] = c; }
			if (r >= 0) line[n + r] = 0; }
		if (r == -2) { n = 0; status = 130; continue; }
		if (r < 0) break;
		if (tty && nhist && r < 200) {		/* !! is the line before */
			char *e = strstr(line + n, "!!"), *l = hist + older(nhist); u32 k = strlen(l);
			if (e && n + r + k < LINE - 2) { memmove(e + k, e + 2, strlen(e + 2) + 1); memcpy(e, l, k); r += k - 2; pf("%s\n", line + n); }
		}
		if (tty && nhist && r < 200 && (r = strlen(line + n)) && strstr(line + n, "!$")) {	/* !$ is its last word */
			char *e = strstr(line + n, "!$"), *l = hist + older(nhist), *w = l + strlen(l); u32 k; while (w > l && w[-1] == ' ') w--; k = w - l; while (w > l && w[-1] != ' ') w--; k -= w - l;
			if (n + r + k < LINE - 2) { memmove(e + k, e + 2, strlen(e + 2) + 1); memcpy(e, w, k); r += k - 2; pf("%s\n", line + n); }
		}
		if (tty) remember(line + n);
		if (!complete(line) && n + r < LINE - 2) { n += r; line[n++] = '\n'; line[n] = 0; continue; }
		n = 0;
		run_(line);
		if (exiting) break;
	}
	if (tty) history(1);
}
static int source(const char *f)
{
	int fd = sys(NR_open, f, 0, 0); char *b; u32 n, room;
	if (fd < 0) return fd;
	b = readall(fd, &n, &room); sys(NR_close, fd); if (!b) return -12;
	within(b); sys(NR_munmap, b, room); return 0;
}
/* The USB line does not know the size of the window: the place of its far corner tells. */
int resize_main(int c, char **v)
{
	struct stat64 st; struct termios was, raw; u16 ws[4] = { 0 }; char a[16]; u32 k = 0, h; const char *q; (void)v;
	if (!term(0, &was) || (!c && (sys(NR_ioctl, 0, 0x5413, ws) < 0 || ws[0] || sys(197, 0, &st) < 0 || (u32)st.rdev & 255))) return 1;
	raw = was; raw.l = 0; raw.cc[6] = 0; raw.cc[5] = 3; sys(NR_ioctl, 0, 0x5402, &raw); ps("\0337\033[999;999H\033[6n\0338"); flush();
	while (k < 15 && sys(NR_read, 0, a + k, 1) == 1 && a[k++] != 'R') if (a[0] != 27) { ahead = a[0]; break; }	/* somebody types already */
	sys(NR_ioctl, 0, 0x5402, &was); a[k] = 0; if (!(q = strchr(a, '['))) return 1;
	h = num(q + 1, &q); if (*q != ';' || h < 4) return 1;
	ws[0] = h; ws[1] = num(q + 1, NULL); return sys(NR_ioctl, 0, 0x5414, ws) < 0;
}
static int reads(const char *src)	/* sh -n: is it right? Nothing of it runs */
{ begin(src); dry = 1; list(0, NULL); dry = 0; if (!more && !intr && !*p) return 0; more = intr = 0; syntax(); return 2; }
int sh_main(int c, char **v)
{
	int i, only = 0;
	low = (char *)__builtin_frame_address(0) - 2600; env_[0] = NULL; me = "sh";
	for (i = 0; environ[i]; i++) if (i < NENV) { env_[i] = environ[i]; env_[i + 1] = NULL; }
	setvar("_");				/* moves them all into our own buffer */
	ap = arena; aend = arena + ARENA;
	if (c > 3 && !strcmp(v[1], "-F")) { if ((funcs = page())) { nfuncs = strlen(v[2]) + 1; if (nfuncs > PAGE) nfuncs = 0; memcpy(funcs, v[2], nfuncs); onestring(0); } v += 2; c -= 2; }
	for (; c > 1 && v[1][0] == '-' && v[1][1] && !strchr(v[1], 'c'); v++, c--) { if (strchr(v[1], 'e')) opt_e = 1; if (strchr(v[1], 'x')) opt_x = 1; if (v[1][1] != '-' && strchr(v[1], 'n')) only = 1; if (v[1][1] == '-') { v++, c--; break; } }
	if (c > 2 && v[1][0] == '-' && strchr(v[1], 'c')) { pos = v + 3; npos = c - 3; cmode = 1; if (strchr(v[1], 'e')) opt_e = 1; if (only || strchr(v[1], 'n')) return reads(v[2]); run_(v[2]); return bye(); }
	if (c > 1) {
		u32 n; char *b; int fd = sys(NR_open, v[1], 0, 0);
		if (fd < 0) return fail(v[1], fd), 127;
		b = readall(fd, &n, NULL); sys(NR_close, fd); if (!b) return fail(v[1], 12), 126;
		if (only) return reads(b);
		pos = v + 1; npos = c - 1; run_(b); return bye();
	}
	pos = v; npos = 1;
	tty = term(0, &cooked);
	if (tty) { u32 set[2] = { 6 | 7 << 19, 0 }; interactive = v[0][0] == '-' ? 2 : 1; if (sys(NR_ioctl, 2, 0x540f, &mypg) < 0 || mypg != sys(NR_getpgid, 0)) mypg = 0; sys(NR_sigprocmask, 0, set, 0, 8); }
	if (interactive == 2) resize_main(0, v);
	if (v[0][0] == '-') { run_(". /etc/profile"); if (!env("DESKTOP") && !env("SESSION")) news_once(); }
	interact();
	return bye();
}
