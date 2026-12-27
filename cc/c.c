/* The C front end: text, macros, declarations, expressions, statements. Everything of C99 that makes sense in
 * 420 KB; left out: 64-bit numbers, bit fields, structures as arguments or results. double is a 32-bit float. */
#include "cc.h"
enum { T_EOF, T_NUM = 128, T_REAL, T_STR, T_NAME, T_INC, T_DEC, T_ARROW, T_SHL, T_SHR, T_LE, T_GE, T_EQ, T_NE, T_AND, T_OR, T_DOTS, T_SET /* T_SET + N_ADD.. */ };
enum { W_NONE, W_VOID, W_CHAR, W_SHORT, W_INT, W_LONG, W_FLOAT, W_DOUBLE, W_SIGNED, W_UNSIGNED, W_BOOL, W_STRUCT, W_UNION, W_ENUM, W_TYPEDEF, W_STATIC, W_EXTERN, W_CONST, W_VOLATILE, W_INLINE, W_REGISTER, W_RESTRICT, W_AUTO, W_ATTR, W_LAST,
	W_IF, W_ELSE, W_WHILE, W_FOR, W_DO, W_RETURN, W_BREAK, W_CONTINUE, W_SWITCH, W_CASE, W_DEFAULT, W_GOTO, W_SIZEOF };
static const char words[] = "void\0char\0short\0int\0long\0float\0double\0signed\0unsigned\0_Bool\0struct\0union\0enum\0typedef\0static\0extern\0const\0volatile\0inline\0register\0restrict\0auto\0__attribute__\0\001\0if\0else\0while\0for\0do\0return\0break\0continue\0switch\0case\0default\0goto\0sizeof\0";
struct macro { const char *body; u32 len; int nargs; name *arg[]; };		/* nargs -1: without brackets */
struct input { struct input *up; const char *p, *end, *file; char *base; u32 room; int line, plain; u8 bol; name *busy; };
static struct input *in; static int tok, tint, wantmac = 1; static name *tnm; static float treal; static char *tstr; static u32 tlen; static type *numt;
static int ifs[24], nif;	/* 1: this part counts, 0: not yet, 2: had its turn */
static int idc(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (c >= '0' && c <= '9'); }
static int dig(int c) { return c >= '0' && c <= '9'; }
static void push_text(const char *p, u32 n, const char *file, int line) { struct input *i = mem(sizeof *i); i->up = in; i->p = p; i->end = p + n; i->file = file; i->line = line; i->plain = !file; i->bol = !!file; in = i; }
/* ---- text that grows ---- */
struct buf { char *b; u32 n, room; };
static void add(struct buf *b, const char *s, u32 n) { if (b->n + n + 1 > b->room) { u32 r = b->room ? b->room * 2 : 64; char *q; while (r < b->n + n + 1) r *= 2; q = tmp_(r); memcpy(q, b->b, b->n); b->b = q; b->room = r; } memcpy(b->b + b->n, s, n); b->n += n; b->b[b->n] = 0; }
static const char *quoted(const char *p, const char *e) { int q = *p++; while (p < e && *p != q && *p != '\n') { if (*p == '\\') p++; p++; } return p < e ? p + 1 : e; }
static const char *blank(const char *p, const char *e, int nl)	/* skips blanks and comments; with nl line ends too */
{
	for (; p < e; ) {
		if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\f') p++; else if (*p == '\n' && nl) p++; else if (*p == '\\' && p[1] == '\n') p += 2;
		else if (*p == '/' && p[1] == '*') { for (p += 2; p < e && !(*p == '*' && p[1] == '/'); p++) ; p += 2; } else if (*p == '/' && p[1] == '/') while (p < e && *p != '\n') p++; else break;
	}
	return p > e ? e : p;
}
static u32 numlen(const char *p, const char *e) { const char *s = p; while (p < e && (idc(*p) || *p == '.' || ((*p == '+' || *p == '-') && p > s && (p[-1] | 32) == 'e' && !(s[0] == '0' && (s[1] | 32) == 'x')))) p++; return p - s; }
/* Reads the arguments of a macro after '('; returns what follows ')' */
static const char *margs(struct macro *m, const char *p, const char *e, const char **a, u32 *al, const char *nm)
{
	int n = 0, depth = 0; const char *s = p;
	for (;; ) {
		if (p >= e) die("the brackets of '@' are not closed", nm);
		if (*p == '"' || *p == '\'') { p = quoted(p, e); continue; }
		if (*p == '/' && (p[1] == '*' || p[1] == '/')) { p = blank(p, e, 0); continue; }
		if (*p == '(' || *p == '[' || *p == '{') depth++;
		if (!depth && (*p == ')' || (*p == ',' && !(n == m->nargs - 1 && m->arg[n] == intern("__VA_ARGS__", 11))))) { if (n >= m->nargs && !(n == 0 && m->nargs == 0)) die("too many arguments for '@'", nm); if (n < 12) { while (s < p && (u8)*s <= ' ') s++; a[n] = s; for (al[n] = p - s; al[n] && (u8)s[al[n] - 1] <= ' '; al[n]--) ; } n++; if (*p == ')') { p++; break; } s = ++p; continue; }
		if (*p == ')' || *p == ']' || *p == '}') depth--;
		p++;
	}
	if (n < m->nargs) { if (n == m->nargs - 1 && m->arg[n] == intern("__VA_ARGS__", 11)) a[n] = "", al[n] = 0; else die("too few arguments for '@'", nm); }
	return p;
}
static void expand(const char *p, const char *e, struct buf *o);
static void one_macro(name *nm, const char **a, u32 *al, struct buf *o)
{
	struct macro *m = nm->mac; const char *p = m->body, *e = p + m->len; struct buf t = { 0 }; int i, paste = 0;
	while (p < e) {
		if (*p == '"' || *p == '\'') { const char *q = quoted(p, e); add(&t, p, q - p); p = q; paste = 0; continue; }
		if (*p == '#' && p[1] == '#') { while (t.n && (u8)t.b[t.n - 1] <= ' ') t.n--; p = blank(p + 2, e, 0); paste = 1; continue; }
		if (*p == '#' && m->nargs >= 0) { const char *q = blank(p + 1, e, 0); u32 n = 0, k; while (q + n < e && idc(q[n])) n++; for (i = 0; i < m->nargs; i++) if (m->arg[i] == intern(q, n)) { add(&t, "\"", 1); for (k = 0; k < al[i]; k++) { if (a[i][k] == '"' || a[i][k] == '\\') add(&t, "\\", 1); add(&t, a[i] + k, 1); } add(&t, "\"", 1); break; } p = q + n; continue; }
		if (idc(*p)) {
			u32 n = dig(*p) ? numlen(p, e) : 0; name *w; const char *q; if (!n) while (p + n < e && idc(p[n])) n++;
			w = dig(*p) ? NULL : intern(p, n); q = blank(p + n, e, 0);
			for (i = 0; w && i < m->nargs; i++) if (m->arg[i] == w) break;
			if (!w || i >= m->nargs) add(&t, p, n); else if (paste || (q + 1 < e && *q == '#' && q[1] == '#')) add(&t, a[i], al[i]); else expand(a[i], a[i] + al[i], &t);
			p += n; paste = 0; continue;
		}
		if (p[0] == '/' && (p[1] == '*' || p[1] == '/')) { p = blank(p, e, 0); add(&t, " ", 1); continue; }
		add(&t, *p == '\n' || *p == '\\' ? " " : p, 1); if ((u8)*p > ' ') paste = 0; p++;
	}
	nm->busy = 1; expand(t.b, t.b + t.n, o); nm->busy = 0;
}
static void expand(const char *p, const char *e, struct buf *o)
{
	const char *a[12]; u32 al[12];
	while (p < e) {
		if (*p == '"' || *p == '\'') { const char *q = quoted(p, e); add(o, p, q - p); p = q; continue; }
		if (idc(*p)) {
			u32 n = dig(*p) ? numlen(p, e) : 0; name *w; const char *q; if (!n) while (p + n < e && idc(p[n])) n++;
			if (dig(*p) || !(w = intern(p, n))->mac || w->busy) { add(o, p, n); p += n; continue; }
			q = p + n; if (w->mac->nargs >= 0) { q = blank(q, e, 1); if (q >= e || *q != '(') { add(o, p, n); p += n; continue; } q = margs(w->mac, q + 1, e, a, al, w->s_); }
			add(o, " ", 1); one_macro(w, a, al, o); add(o, " ", 1); p = q; continue;
		}
		add(o, p++, 1);
	}
}
/* ---- lines that begin with # ---- */
static int constant(void); static void next(void); static node *expr(void);
static void define(const char *p, const char *e)
{
	struct macro *m; name *args[12]; int na = -1; u32 n = 0; name *nm; p = blank(p, e, 0); while (p + n < e && idc(p[n])) n++; if (!n) die("#define needs a name", NULL);
	nm = intern(p, n); p += n;
	if (p < e && *p == '(') { na = 0; for (p = blank(p + 1, e, 0); p < e && *p != ')'; p = blank(p, e, 0)) { for (n = 0; p + n < e && idc(p[n]); n++) ; if (!n && *p == '.') { args[na++] = intern("__VA_ARGS__", 11); p += 3; continue; } if (!n || na == 12) die("this is not a good #define", NULL); args[na++] = intern(p, n); p = blank(p + n, e, 0); if (*p == ',') p++; } p++; }
	p = blank(p, e, 0); n = p < e ? e - p : 0; while (n && (u8)p[n - 1] <= ' ') n--;
	m = mem(sizeof *m + (na > 0 ? na : 0) * sizeof(name *)); m->nargs = na; memcpy(m->arg, args, (na > 0 ? na : 0) * sizeof(name *)); { char *b = mem(n + 1); memcpy(b, p, n); m->body = b; m->len = n; }	/* the file is given back at its end */
	nm->mac = m;
}
void c_define(const char *s) { u32 n = strlen(s); char *b = mem(n + 4); memcpy(b, s, n + 1); { char *q = strchr(b, '='); if (q) *q = ' '; else memcpy(b + n, " 1", 3), n += 2; } define(b, b + n); }
static void include(const char *p, const char *e)
{
	char path[128], q = *p == '<' ? '>' : '"'; const char *f; char *b; u32 n = 0, k = 0, len, room; if (*p != '<' && *p != '"') die("#include needs <name> or \"name\"", NULL);
	for (p++; p + n < e && p[n] != q; n++) ; if (n > 80) die("this name is too long", NULL);
	if (q == '"') { f = in->file; for (len = strlen(f); len && f[len - 1] != '/'; len--) ; if (len < 40) { memcpy(path, f, len); k = len; } memcpy(path + k, p, n); path[k + n] = 0; if ((b = whole(path, &len, &room))) goto got; }
	{ const char *inc = env("CC_INCLUDE"); if (!inc) inc = "/usr/include/"; k = strlen(inc); memcpy(path, inc, k); memcpy(path + k, p, n); path[k + n] = 0; }
	if (!(b = whole(path, &len, &room))) { path[k + n] = 0; die("there is no file '@'", path + k); }
got:	{ char *c = mem(strlen(path) + 1); struct input *i; int depth = 0; for (i = in; i; i = i->up) depth++; if (depth > 12) die("these files include each other", NULL); memcpy(c, path, strlen(path) + 1); { static name *seen[40]; static int ns; name *t = intern(c, strlen(c)); int j; for (j = 0; j < ns; j++) if (seen[j] == t && strstr(b, "#pragma once")) return; if (ns < 40) seen[ns++] = t; } push_text(b, len, c, 1); in->base = b; in->room = room; }
}
static void directive(void)
{
	const char *p = in->p + 1, *e = p, *w; u32 n = 0; int on = !nif || ifs[nif - 1] == 1; struct input *me_ = in;
	while (e < in->end && *e != '\n') { if (*e == '\\' && e + 1 < in->end && e[1] == '\n') in->line++, e++; else if (*e == '/' && e[1] == '*') { for (e += 2; e < in->end && !(*e == '*' && e[1] == '/'); e++) if (*e == '\n') in->line++; } e++; }
	in->p = e; w = p = blank(p, e, 0); while (p + n < e && idc(p[n])) n++; p = blank(p + n, e, 0);
#define IS(s) (n == sizeof s - 1 && !memcmp(w, s, n))
	if (IS("ifdef") || IS("ifndef")) { u32 k = 0; int d; while (p + k < e && idc(p[k])) k++; d = !!intern(p, k)->mac; if (nif == 24) die("#if inside #if, too deep", NULL); ifs[nif++] = !on ? 2 : d == IS("ifdef"); return; }
	if (IS("if") || IS("elif")) {
		int v = 0, was = IS("elif") ? nif ? ifs[nif - 1] : (die("#elif without #if", NULL), 0) : 0; if (IS("elif") && nif > 1 && ifs[nif - 2] != 1) was = 2;
		if (IS("if") ? on : !was) {
			struct buf t = { 0 }, o = { 0 }; const char *q = p; struct input *keep = in; int kt = tok;	/* defined X first, then the macros, then it is an expression */
			while (q < e) { u32 k = 0; while (q + k < e && idc(q[k])) k++; if (k == 7 && !memcmp(q, "defined", 7)) { int br; q = blank(q + 7, e, 0); br = *q == '('; if (br) q = blank(q + 1, e, 0); for (k = 0; q + k < e && idc(q[k]); k++) ; add(&t, intern(q, k)->mac ? "1" : "0", 1); q = blank(q + k, e, 0); if (br && *q == ')') q++; } else if (k) add(&t, q, k), q += k; else if (*q == '/' && (q[1] == '/' || q[1] == '*')) q = blank(q, e, 0); else add(&t, q++, 1); }
			expand(t.b, t.b + t.n, &o); add(&o, " ;", 2); push_text(o.b, o.n, NULL, 0); in->up = NULL; wantmac = 2; next(); v = !!constant(); wantmac = 1; in = keep; tok = kt;
		}
		if (IS("if")) { if (nif == 24) die("#if inside #if, too deep", NULL); ifs[nif++] = !on ? 2 : v; } else ifs[nif - 1] = was ? 2 : v; return;
	}
	if (IS("else")) { if (!nif) die("#else without #if", NULL); ifs[nif - 1] = ifs[nif - 1] ? 2 : 1; return; }
	if (IS("endif")) { if (!nif) die("#endif without #if", NULL); nif--; return; }
	if (!on || !n) return;
	if (IS("define")) { if (me_->p) define(p, e); } else if (IS("undef")) { u32 k = 0; while (p + k < e && idc(p[k])) k++; intern(p, k)->mac = NULL; }
	else if (IS("include")) include(p, e); else if (IS("error")) { char *c = mem(e - p + 1); memcpy(c, p, e - p); die("@", c); } else if (!IS("pragma") && !IS("line")) { char *c = mem(n + 1); memcpy(c, w, n); die("#@ is not known", c); }
}
static int esc(const char **p)
{ int c = (u8)*(*p)++, v; if (c != '\\') return c; c = *(*p)++; if (c >= '0' && c <= '7') { v = c - '0'; if (**p >= '0' && **p <= '7') v = v * 8 + *(*p)++ - '0'; if (**p >= '0' && **p <= '7') v = v * 8 + *(*p)++ - '0'; return (u8)v; }
  switch (c) { case 'n': return 10; case 't': return 9; case 'r': return 13; case 'e': return 27; case 'a': return 7; case 'b': return 8; case 'f': return 12; case 'v': return 11; case 'x': for (v = 0; idc(c = **p | 32) && (dig(c) || (c >= 'a' && c <= 'f')); (*p)++) v = v * 16 + (dig(c) ? c - '0' : c - 'a' + 10); return (u8)v; case 'z': return 0; } return c; }
static float decimal(const char *p, const char *e) { double v = 0, t = 1; int x = 0, s; while (p < e && dig(*p)) v = v * 10 + *p++ - '0'; if (p < e && *p == '.') for (p++; p < e && dig(*p); p++) v = v * 10 + *p - '0', x--; if (p < e && (*p | 32) == 'e') { int k = 0; p++; s = *p == '-'; if (*p == '-' || *p == '+') p++; while (p < e && dig(*p)) k = k * 10 + *p++ - '0'; x += s ? -k : k; } if (x < -60) x = -60; if (x > 60) x = 60; for (s = x < 0 ? -x : x; s; s--) t *= 10; return x < 0 ? v / t : v * t; }
float number_text(const char *p, const char *e) { return decimal(p, e); }
static void next(void)
{
	const char *p, *e; int c;
again:	if (!in) { tok = T_EOF; return; }
	for (p = in->p, e = in->end; ; p++) {
		if (p >= e) { in->p = p; if (in->plain && !in->up) { tok = T_EOF; return; } if (in->base) sys(NR_munmap, in->base, in->room); in = in->up; if (in) goto again; if (nif) die("an #if has no #endif", NULL); tok = T_EOF; return; }
		c = *p; if (c == '\n') { if (!in->plain) in->line++; in->bol = 1; continue; } if ((u8)c <= ' ') continue;
		if (c == '\\' && p + 1 < e && p[1] == '\n') { p++; if (!in->plain) in->line++; continue; }
		if (c == '/' && p + 1 < e && p[1] == '/') { while (p < e && *p != '\n') p++; p--; continue; }
		if (c == '/' && p + 1 < e && p[1] == '*') { for (p += 2; p < e && !(*p == '*' && p[1] == '/'); p++) if (*p == '\n' && !in->plain) in->line++; if (p >= e) die("a comment has no end", NULL); p++; continue; }
		if (c == '#' && in->bol && !in->plain) { in->p = p; line_ = in->line; file_ = in->file; directive(); goto again; }
		if (nif && ifs[nif - 1] != 1 && wantmac == 1) { if (c == '"' || c == '\'') p = quoted(p, e) - 1; in->bol = 0; continue; }
		break;
	}
	in->bol = 0; if (!in->plain) line_ = in->line, file_ = in->file;
	if (dig(c) || (c == '.' && p + 1 < e && dig(p[1]))) {
		u32 n = numlen(p, e), i; int real_ = 0; const char *q; in->p = p + n; if (!(c == '0' && (p[1] | 32) == 'x')) for (i = 0; i < n; i++) if (p[i] == '.' || (p[i] | 32) == 'e') real_ = 1;
		if (real_) { treal = decimal(p, p + n); tok = T_REAL; return; }
		numt = &t_int; { u32 v = 0, b = 10, d; q = p; if (c == '0' && n > 1) { b = 8; q++; if ((*q | 32) == 'x') b = 16, q++; else if ((*q | 32) == 'b') b = 2, q++; } for (; q < p + n; q++) { d = dig(*q) ? *q - '0' : (*q | 32) - 'a' + 10; if (d >= b) break; v = v * b + d; } if (b != 10 && v >> 31) numt = &t_uint; if (b == 10 && v >> 31) numt = &t_uint; tint = v; }
		for (; q < p + n; q++) if ((*q | 32) == 'u') numt = &t_uint; else if ((*q | 32) != 'l') die("this is not a number", NULL);
		tok = T_NUM; return;
	}
	if (idc(c)) {
		u32 n = 0; while (p + n < e && idc(p[n])) n++; tnm = intern(p, n); in->p = p + n; tok = T_NAME;
		if (tnm->mac && !in->plain) {
			const char *a[12], *q; u32 al[12]; struct buf o = { 0 }; name *w = tnm;
			if (w->mac->nargs >= 0) { q = blank(p + n, e, 1); if (q >= e || *q != '(') return; q = margs(w->mac, q + 1, e, a, al, w->s_); for (const char *k = p; k < q; k++) if (*k == '\n') in->line++; in->p = q; }
			one_macro(w, a, al, &o); push_text(o.b ? o.b : "", o.n, NULL, 0); goto again;
		}
		if (tnm->mac == NULL && n == 8 && !memcmp(p, "__LINE__", 8)) tok = T_NUM, tint = line_, numt = &t_int; else if (n == 8 && !memcmp(p, "__FILE__", 8)) tok = T_STR, tstr = (char *)file_, tlen = strlen(file_);
		return;
	}
	if (c == '"') {	/* neighbours are one text */
		struct buf o = { 0 }; const char *q = quoted(p, e), *f = p + 1; if (q[-1] != '"') die("a text has no closing quote", NULL);
		for (;;) { while (f < q - 1) { char ch = esc(&f); add(&o, &ch, 1); } { const char *k = blank(q, e, 1); if (k < e && *k == '"') { for (; q < k; q++) if (*q == '\n' && !in->plain) in->line++; q = quoted(k, e); f = k + 1; continue; } } break; }
		in->p = q; tok = T_STR; tstr = o.b ? o.b : (char *)""; tlen = o.n; return;
	}
	if (c == '\'') { p++; tint = (signed char)0; tint = esc(&p); if (*p != '\'') die("a character has no closing quote", NULL); in->p = p + 1; tok = T_NUM; numt = &t_int; return; }
	{ static const char two[] = "++--->"; int d = p + 1 < e ? p[1] : 0, t = p + 2 < e ? p[2] : 0, n = 2; tok = c; (void)two;
	  if (c == '+' && d == '+') tok = T_INC; else if (c == '-' && d == '-') tok = T_DEC; else if (c == '-' && d == '>') tok = T_ARROW; else if (c == '&' && d == '&') tok = T_AND; else if (c == '|' && d == '|') tok = T_OR; else if (c == '=' && d == '=') tok = T_EQ; else if (c == '!' && d == '=') tok = T_NE;
	  else if (c == '<' && d == '<') { if (t == '=') tok = T_SET + N_SHL, n = 3; else tok = T_SHL; } else if (c == '>' && d == '>') { if (t == '=') tok = T_SET + N_SHR, n = 3; else tok = T_SHR; } else if (c == '<' && d == '=') tok = T_LE; else if (c == '>' && d == '=') tok = T_GE; else if (c == '.' && d == '.' && t == '.') tok = T_DOTS, n = 3;
	  else if (d == '=' && strchr("+-*/%&|^", c)) tok = T_SET + (c == '+' ? N_ADD : c == '-' ? N_SUB : c == '*' ? N_MUL : c == '/' ? N_DIV : c == '%' ? N_MOD : c == '&' ? N_AND : c == '|' ? N_OR : N_XOR); else n = 1; in->p = p + n; }
}
/* ---- parsing ---- */
static void need_(int t) { char b[2] = { t, 0 }; if (tok != t) die("'@' is missing here", b); next(); }
static int skip(int t) { if (tok != t) return 0; next(); return 1; } static int word(int w) { if (tok != T_NAME || tnm->kw != w) return 0; next(); return 1; }
static int istype(void) { return tok == T_NAME && ((tnm->kw && tnm->kw < W_LAST) || (!tnm->kw && tnm->s && tnm->s->kind == K_TYPE)); }
static type *base(int *store); static type *declarator(type *t, name **nm, sym **par); static node *unary(void), *assignment(void);
static type *type_name(void) { name *n = NULL; int st; type *t = declarator(base(&st), &n, NULL); return t; }
static int constant(void) { node *n = expr(); if (n->op != N_NUM || n->t->k == T_FLOAT) die("this has to be a number that is known now", NULL); return n->v; }
static int constant1(void) { node *n = assignment(); if (n->op != N_NUM || n->t->k == T_FLOAT) die("this has to be a number that is known now", NULL); return n->v; }
static type *structure(int uni)
{
	name *nm = NULL; sym *s = NULL, **q; type *t; u32 size = 0, al = 1; if (tok == T_NAME && !tnm->kw) { nm = tnm; next(); s = nm->tag; }
	if (tok != '{') { if (!nm) die("a structure needs a name or { }", NULL); if (!s) { t = mem(sizeof *t); t->k = T_STRUCT; t->uni = uni; declare(nm, t, K_TAG); return t; } return s->t; }
	if (s && !s->t->size) t = s->t; else { t = mem(sizeof *t); t->k = T_STRUCT; t->uni = uni; if (nm) declare(nm, t, K_TAG); }
	next(); q = &t->m;
	while (!skip('}')) {
		int st; type *b = base(&st);
		if (skip(';')) { if (b->k == T_STRUCT) { sym *m, *whole_ = mem(MEMBER); u32 o; size = uni ? 0 : (size + b->align - 1) & ~(b->align - 1); o = size; whole_->t = b; whole_->off = o; *q = whole_; q = &whole_->next; for (m = b->m; m; m = m->next) { sym *c = mem(MEMBER); memcpy(c, m, MEMBER); c->off += o; c->next = NULL; c->v = 1;	/* its members are reached by name, but filled as one */ *q = c; q = &c->next; } if (b->align > al) al = b->align; if (uni) { if (b->size > t->size) t->size = b->size; } else size = o + b->size; } continue; }
		do { name *n = NULL; type *u = declarator(b, &n, NULL); sym *m = mem(MEMBER); if (tok == ':') die("bit fields are not supported", NULL); if (!n) die("a member needs a name", NULL); if (u->k == T_FUNC || (!u->size && u->k != T_ARRAY) || u->k == T_VOID) die("'@' has a type without a size", n->s_); m->nm = n; m->t = u; m->off = uni ? 0 : (size + u->align - 1) & ~(u->align - 1); if (uni) { if (u->size > t->size) t->size = u->size; } else size = m->off + u->size; if (u->align > al) al = u->align; *q = m; q = &m->next; } while (skip(','));
		need_(';');
	}
	if (!t->m) die("this structure is empty", NULL);
	if (uni) size = t->size; t->align = al; t->size = (size + al - 1) & ~(al - 1); return t;
}
static type *enumeration(void)
{
	int v = 0; name *nm = NULL; if (tok == T_NAME && !tnm->kw) nm = tnm, next(); if (tok != '{') { if (!nm) die("an enum needs a name or { }", NULL); return &t_int; } next();
	while (tok != '}') { name *n = tnm; sym *s; if (tok != T_NAME) die("a name is missing here", NULL); next(); if (skip('=')) v = constant1(); s = declare(n, &t_int, K_ENUM); s->v = v++; if (!skip(',')) break; }
	need_('}'); return &t_int;
}
static void attribute(void) { int d = 0; do { if (tok == '(') d++; if (tok == ')') d--; if (tok == T_EOF) die("')' is missing here", NULL); next(); } while (d); }
static type *base(int *store)	/* the type at the beginning of a declaration */
{
	int k = 0, sg = 0, un = 0, sh = 0, lo = 0, any = 0; type *t = NULL; *store = 0;
	for (; tok == T_NAME; any = 1) {
		int w = tnm->kw; if (!w) { if (t || k || sg || un || sh || lo || !tnm->s || tnm->s->kind != K_TYPE) break; t = tnm->s->t; next(); continue; } if (w >= W_LAST) break;
		next();
		switch (w) { case W_STRUCT: t = structure(0); break; case W_UNION: t = structure(1); break; case W_ENUM: t = enumeration(); break; case W_TYPEDEF: case W_STATIC: case W_EXTERN: *store = w; break; case W_SIGNED: sg = 1; break; case W_UNSIGNED: un = 1; break; case W_SHORT: sh = 1; break; case W_LONG: lo++; break; case W_ATTR: attribute(); break; case W_VOID: case W_CHAR: case W_INT: case W_FLOAT: case W_DOUBLE: case W_BOOL: k = w; }
	}
	if (!any || (!t && !k && !sg && !un && !sh && !lo)) { if (any && *store) die("the type is missing", NULL); die(tok == T_NAME ? "'@' is not known" : "a type is missing here", tok == T_NAME ? tnm->s_ : NULL); }
	if (lo > 1) die("64-bit numbers (long long) are not supported", NULL);
	if (t) return t; { extern type t_schar; if (k == W_CHAR) return sg ? &t_schar : un ? &t_uchar : &t_char; }
	if (k == W_VOID) return &t_void; if (k == W_BOOL) return &t_bool; if (k == W_FLOAT || k == W_DOUBLE) return &t_float; if (sh) return un ? &t_ushort : &t_short; return un ? &t_uint : &t_int;
}
static type *suffix(type *t, sym **par)
{
	if (skip('[')) { int n = -1; type *a; while (word(W_CONST) || word(W_STATIC) || word(W_RESTRICT)) ; if (tok != ']') { n = constant(); if (n < 0) die("an array cannot have less than 0 elements", NULL); } need_(']'); t = suffix(t, NULL); if (!t->size || t->k == T_FUNC) die("an array of something without a size", NULL); a = array_of(t, n < 0 ? 0 : n); if (n < 0) a->open = 1; return a; }
	if (tok == '(') {
		type *f; sym **q; next(); f = func_of(NULL); q = &f->m;
		if (tok == ')') f->open = 1;
		while (tok != ')') {
			name *n = NULL; int st; type *p; sym *s; if (skip(T_DOTS)) { f->vararg = 1; break; }
			p = declarator(base(&st), &n, NULL); if (p->k == T_VOID) { if (tok != ')') die("a parameter cannot be void", NULL); break; }
			if (p->k == T_ARRAY) p = ptr_to(p->of); if (p->k == T_FUNC) p = ptr_to(p); if (p->k == T_STRUCT) die("structures are passed by address here: use a pointer", NULL);
			s = mem(MEMBER); s->nm = n; s->t = p; *q = s; q = &s->next; if (!skip(',')) break;
		}
		need_(')'); f->of = suffix(t, NULL); if (f->of->k == T_STRUCT) die("a structure cannot be a result here: use a pointer", NULL); if (par) *par = f->m; return f;
	}
	return t;
}
static type *declarator(type *t, name **nm, sym **par)
{
	while (tok == '*' || (tok == T_NAME && (tnm->kw == W_CONST || tnm->kw == W_VOLATILE || tnm->kw == W_RESTRICT || tnm->kw == W_ATTR))) { if (tok == '*') t = ptr_to(t), next(); else if (word(W_ATTR)) attribute(); else next(); }
	if (tok == 40) {	/* (*name)(..): what is outside belongs to what is inside */
		const char *q = blank(in->p, in->end, 1); if (*q == '*' || *q == '(' || (idc(*q) && *q != ')')) { u32 n = 0; name *w; while (q + n < in->end && idc(q[n])) n++; w = n ? intern(q, n) : NULL; if (!w || !((w->kw && w->kw < W_LAST) || (w->s && w->s->kind == K_TYPE))) { type *hole = mem(sizeof *hole), *r, *o; hole->k = T_VOID; hole->size = hole->align = 4; next(); r = declarator(hole, nm, par); need_(')'); o = suffix(t, r == hole ? par : NULL); if (r == hole) return o; { type *keep = hole->ptr; *hole = *o; hole->ptr = keep; } if (r->k == T_ARRAY && r->of == hole) r->size = r->n * hole->size, r->align = hole->align; return r; } }
	}
	if (tok == T_NAME && !tnm->kw) { *nm = tnm; next(); }
	t = suffix(t, par); while (word(W_ATTR)) attribute(); return t;
}
/* ---- expressions ---- */
static name *cur; static sym *curf;
static node *primary(void)
{
	node *n;
	if (tok == T_NUM) { n = number(tint, numt); next(); return n; } if (tok == T_REAL) { n = real(treal); next(); return n; }
	if (tok == T_STR) { n = text(tstr, tlen); next(); return n; }
	if (skip('(')) { n = expr(); need_(')'); return n; }
	if (tok == T_NAME && !tnm->kw) {
		name *nm = tnm; sym *s = nm->s; next();
		if (wantmac == 2) return number(0, &t_int);
		if (!s) { if (!strcmp(nm->s_, "__func__")) return text(cur->s_, strlen(cur->s_)); die(tok == '(' ? "'@' is not known: is an #include missing?" : "'@' is not known", nm->s_); }
		if (s->kind == K_ENUM) return number(s->v, &t_int); if (s->kind == K_TYPE) die("'@' is a type", nm->s_); return var(s);
	}
	die(tok == T_NAME ? "'@' is not expected here" : tok == T_EOF ? "the file ends too early" : "this is not expected here", tok == T_NAME ? tnm->s_ : NULL);
}
static node *postfix(node *n)
{
	for (;;) {
		if (skip('[')) { node *i = expr(); need_(']'); n = deref(binary(N_ADD, n, i)); }
		else if (skip('(')) { node *first = NULL, **q = &first; int k = 0; while (tok != ')') { node *a = decay(assignment()); a->next = NULL; *q = a; q = &a->next; k++; if (!skip(',')) break; } need_(')'); n = call(n, first, k); }
		else if (skip('.')) { if (tok != T_NAME) die("a name is missing here", NULL); n = member(n, tnm); next(); } else if (skip(T_ARROW)) { if (tok != T_NAME) die("a name is missing here", NULL); n = member(deref(n), tnm); next(); }
		else if (tok == T_INC || tok == T_DEC) { n = update(tok == T_INC ? N_ADD : N_SUB, n, number(1, &t_int), 1); next(); } else return n;
	}
}
static node *arith(node *n) { n = decay(n); return isint(n->t) && n->t->size < 4 ? cast(n, &t_int) : n; }
static void initialise(sym *s, type *t, u32 off, node ***q);
static type *sized(type *t);
static node *unary(void)
{
	node *n; int t = tok;
	switch (t) {
	case '-': next(); n = arith(unary()); if (n->op == N_NUM) return n->t->k == T_FLOAT ? number(n->v ^ 0x80000000, n->t) : number(-(u32)n->v, n->t); if (!num_(n->t)) die("this has no minus", NULL); return mk(N_NEG, n->t, n, NULL);
	case '+': next(); return arith(unary()); case '!': next(); n = truth(unary()); return n->op == N_NUM ? number(!n->v, &t_int) : mk(N_NOT, &t_int, n, NULL);
	case '~': next(); n = arith(unary()); if (!isint(n->t)) die("this needs whole numbers", NULL); return n->op == N_NUM ? number(~n->v, n->t) : mk(N_COM, n->t, n, NULL);
	case '*': next(); n = unary(); if (n->t->k == T_FUNC) return n; return deref(n); case '&': next(); n = unary(); { type *a = n->t; n = addr_of(n); n->t = ptr_to(a); } return n;
	case T_INC: case T_DEC: next(); return update(t == T_INC ? N_ADD : N_SUB, unary(), number(1, &t_int), 0);
	case '(': { next(); if (istype()) {
		type *y = type_name(); need_(')');
		if (tok == '{') { sym *s; node *list = NULL, **q = &list, *r; if (!curf) die("this is only possible inside functions", NULL); y = sized(y); s = local(NULL, y); s->taken = 1; initialise(s, y, 0, &q); r = var(s); for (n = list; n; n = n->next) { node *c = tmp_(sizeof *c); *c = *n->a; r = mk(N_COMMA, r->t, c, r); } /* the order does not matter */ if (y->k == T_ARRAY || y->k == T_STRUCT) { node *a = addr_of(var(s)); node *z = r; while (z->op == N_COMMA && z->b->op == N_COMMA) z = z->b; if (z->op == N_COMMA) z->b = a; else r = a; for (z = r; z->op == N_COMMA; z = z->b) z->t = a->t; r = deref(r); r->t = y; } return postfix(r); }
		return cast(unary(), y); }
		n = expr(); need_(')'); return postfix(n); }
	}
	if (word(W_SIZEOF)) { type *y; if (tok == '(') { next(); if (istype()) y = type_name(), need_(')'); else { n = expr(); need_(')'); y = postfix(n)->t; } } else y = unary()->t; if (!y->size && y->k != T_ARRAY) die("the size of this type is not known", NULL); return number(y->size, &t_uint); }
	return postfix(primary());
}
static int rank(int *op)
{
	switch (tok) { case '*': *op = N_MUL; return 10; case '/': *op = N_DIV; return 10; case '%': *op = N_MOD; return 10; case '+': *op = N_ADD; return 9; case '-': *op = N_SUB; return 9; case T_SHL: *op = N_SHL; return 8; case T_SHR: *op = N_SHR; return 8; case '<': *op = N_LT; return 7; case '>': *op = N_GT; return 7; case T_LE: *op = N_LE; return 7; case T_GE: *op = N_GE; return 7;
	case T_EQ: *op = N_EQ; return 6; case T_NE: *op = N_NE; return 6; case '&': *op = N_AND; return 5; case '^': *op = N_XOR; return 4; case '|': *op = N_OR; return 3; case T_AND: *op = N_LAND; return 2; case T_OR: *op = N_LOR; return 1; } return 0;
}
static node *climb(int min) { node *a = unary(), *b; int op, r; while ((r = rank(&op)) >= min && r) { next(); b = climb(r + 1); a = binary(op, a, b); } return a; }
static node *assignment(void)
{
	node *n = climb(1), *a; if (skip('?')) { a = expr(); need_(':'); return cond(n, a, assignment()); }
	if (tok == '=') { next(); return assign(n, assignment()); } if (tok >= T_SET + N_ADD && tok <= T_SET + N_SHR) { int op = tok - T_SET; next(); return update(op, n, assignment(), 0); } return n;
}
static node *expr(void) { node *n = assignment(), *b; while (skip(44)) { b = decay(assignment()); n = mk(N_COMMA, b->t, n, b); } return n; }
/* ---- initial values ---- */
static void put_static(sym *s, type *t, u32 off, node *n)
{
	u8 *p; int k; n = t->k == T_PTR && (n->op == N_ADDR || decay(n)->op == N_ADDR) ? decay(n) : cast(n, t);
	if (n->op == N_NUM) { p = data_ + s->off + off; for (k = 0; k < (int)t->size; k++) p[k] = n->v >> 8 * k; return; }
	if (n->op != N_ADDR || t->size != 4) die("this has to be known when the program is made", NULL);
	data_ref(s->off + off, n);
}
static void one(sym *s, type *t, u32 off, node *n, node ***q)
{
	node *v, *e; if (!q) { put_static(s, t, off, n); return; }
	v = var(s); v->t = t; v->v = off; e = mk(S_EXPR, NULL, assign(v, n), NULL); **q = e; *q = &e->next;
}
static int length(void)	/* elements of an initialiser for an array without a size: counted ahead in the text */
{
	const char *p = in->p, *e = in->end; int d = 0, n = 0, any = 0;
	for (; p < e; p++) { p = blank(p, e, 1); if (p >= e) break; if (*p == '"' || *p == '\'') { p = quoted(p, e) - 1; any = 1; continue; } if (*p == '{' || *p == '(' || *p == '[') { if (*p == '[' && !d && !any) die("give the array a size when elements have numbers", NULL); d++; any = 1; } else if (*p == '}' && !d) return n + any; else if (*p == '}' || *p == ')' || *p == ']') d--; else if (*p == ',' && !d) n++, any = 0; else any = 1; }
	die("'}' is missing here", NULL);
}
static sym *after(sym *m) { do m = m->next; while (m && m->v); return m; }
static type *deeper(type *t, u32 *off)	/* .a[1].b = after the first step */
{
	sym *m; int i;
	for (;;) {
		if (skip('[')) { i = constant(); need_(']'); if (t->k != T_ARRAY || i < 0 || i >= t->n) die("the array has no such element", NULL); t = t->of; *off += i * t->size; }
		else if (tok == '.') { next(); if (t->k != T_STRUCT) die("this is not a structure", NULL); for (m = t->m; m && m->nm != tnm; m = m->next) ; if (!m) die("there is no member '@'", tnm->s_); next(); *off += m->off; t = m->t; } else break;
	}
	need_('='); return t;
}
static void initialise(sym *s, type *t, u32 off, node ***q)
{
	int br;
	if (t->k == T_ARRAY && t->of->size == 1 && (tok == T_STR || (tok == '{' && *blank(in->p, in->end, 1) == '"'))) { u32 i; br = skip('{'); if (tlen > (u32)t->n) die("this text is too long for the array", NULL); for (i = 0; i < (u32)t->n && i < tlen + 1; i++) one(s, t->of, off + i, number(i < tlen ? tstr[i] : 0, &t_int), q); next(); if (br) { skip(','); need_('}'); } return; }
	if (t->k == T_ARRAY) { int i = 0; br = skip('{'); while (tok != '}' && (br || i < t->n)) { type *u = t->of; u32 o = 0; if (br && skip('[')) { i = constant(); need_(']'); u = deeper(u, &o); } if (i < 0 || i >= t->n) die("too many values for this array", NULL); initialise(s, u, off + o + i++ * t->of->size, q); if (!br && i == t->n) break; if (!skip(',')) break; } if (br) need_('}'); return; }
	if (t->k == T_STRUCT) {
		sym *m = t->m; br = tok == '{';
		if (!br && q) { node *n = assignment(); if (n->t->k == T_STRUCT) { one(s, t, off, n, q); return; } while (m->t->k == T_STRUCT) m = m->t->m; one(s, m->t, off + m->off, n, q); m = after(t->m); if (t->uni) return; while (m && skip(',')) initialise(s, m->t, off + m->off, q), m = after(m); return; }
		skip('{'); while (tok != '}' && (br || m)) { type *u = NULL; u32 o = 0; if (br && tok == '.') { next(); for (m = t->m; m && m->nm != tnm; m = m->next) ; if (!m) die("there is no member '@'", tnm->s_); next(); u = deeper(m->t, &o); } if (!m) die("too many values for this structure", NULL); initialise(s, u ? u : m->t, off + o + m->off, q); m = t->uni ? NULL : after(m); if (!br && !m) break; if (!skip(',')) break; }
		if (br) need_('}'); return;
	}
	br = skip('{'); one(s, t, off, assignment(), q); if (br) { skip(','); need_('}'); }
}
static int scalars(type *t) { sym *m; int n = 0; if (t->k == T_ARRAY) return t->n * scalars(t->of); if (t->k != T_STRUCT) return 1; for (m = t->m; m; m = after(m)) { n += scalars(m->t); if (t->uni) break; } return n; }
static type *sized(type *t) { if (t->k == T_ARRAY && t->open) { if (tok == T_STR) return array_of(t->of, tlen + 1); if (tok == '{') { const char *p = blank(in->p, in->end, 1); if (*p == '"' && t->of->size == 1) { const char *f = p + 1, *e = quoted(p, in->end) - 1; int n = 1; while (f < e) esc(&f), n++; return array_of(t->of, n); } { int n = length(); if ((t->of->k == T_ARRAY && t->of->of->size > 1) || t->of->k == T_STRUCT) if (*p != '{' && *p != '[') { int k = scalars(t->of); n = (n + k - 1) / k; } return array_of(t->of, n); } } } return t; }
/* ---- statements ---- */
struct sw { struct sw *up; node *n; type *t; }; static struct sw *sw_; struct lab { struct lab *next; name *nm; int l, def; }; static struct lab *labs;
static struct lab *labelled(name *n) { struct lab *l; for (l = labs; l; l = l->next) if (l->nm == n) return l; l = tmp_(sizeof *l); l->nm = n; l->l = nuser++; l->next = labs; return labs = l; }
static node *stmt(void);
static void declaration(node ***q)
{
	int st; type *b = base(&st); if (skip(';')) return;
	do {
		name *nm = NULL; type *t = declarator(b, &nm, NULL); sym *s; if (!nm) die("a name is missing here", NULL);
		if (st == W_TYPEDEF) { declare(nm, t, K_TYPE); continue; } if (t->k == T_VOID) die("'@' cannot be void", nm->s_);
		if (t->k == T_FUNC) { if (!nm->s || nm->s->kind != K_FUNC) declare(nm, t, K_FUNC)->off = 0; continue; }
		if (st == W_EXTERN) { if (!nm->s) global(nm, t); continue; }
		{ int init = tok == '='; if (init) next(), t = sized(t); if (t->k == T_ARRAY && t->open) die("'@' needs a size", nm->s_); if (!t->size && t->k != T_ARRAY) die("the size of '@' is not known", nm->s_);
		if (st == W_STATIC) { s = global(nm, t); reserve(s, !init); if (init) initialise(s, t, 0, NULL); continue; }
		s = local(nm, t);
		if (init) {
			if ((t->k == T_ARRAY || t->k == T_STRUCT) && (tok == '{' || tok == T_STR)) {	/* zeros first */
				type *f = func_of(ptr_to(&t_void)); node *a = addr_of(var(s)), *e; a = cast(a, ptr_to(&t_void)); f->open = 1; a->next = number(0, &t_int); a->next->next = number(t->size, &t_int); e = mk(S_EXPR, NULL, call(var(library("memset", f)), a, 3), NULL); **q = e; *q = &e->next;
			}
			initialise(s, t, 0, q);
		} }
	} while (skip(','));
	need_(';');
}
static node *block(void)
{
	node *first = NULL, **q = &first, *n; enter();
	while (tok != '}') { if (tok == T_EOF) die("'}' is missing at the end", NULL); if (istype() && !(tnm->kw == 0 && *blank(in->p, in->end, 1) == ':')) { declaration(&q); continue; } n = stmt(); if (n) { *q = n; q = &n->next; } }
	next(); leave_(); return mk(S_BLOCK, NULL, first, NULL);
}
static node *stmt(void)
{
	node *n, *a, *c, **q; int w = tok == T_NAME ? tnm->kw : 0; int line = line_;
	if (skip(';')) return NULL; if (skip('{')) return block();
	if (tok == T_NAME && !w) { const char *p = blank(in->p, in->end, 1); if (p < in->end && *p == ':') { struct lab *l = labelled(tnm); if (l->def) die("the label '@' is there twice", tnm->s_); l->def = 1; next(); next(); n = mk(S_LABEL, NULL, NULL, NULL); n->v = l->l; if (tok != '}' && !istype()) a = stmt(), n = mk(S_BLOCK, NULL, n, NULL), n->a->next = a; return n; } }
	if (w > W_LAST && w != W_SIZEOF) next(); else w = 0;
	switch (w) {
	case W_IF: need_('('); c = truth(expr()); need_(')'); a = stmt(); n = mk(S_IF, NULL, a, word(W_ELSE) ? stmt() : NULL); n->c = c; n->line = line; if (c->op == N_NUM && !labs) return c->v ? n->a : n->b; return n;
	case W_WHILE: need_('('); depth_++; c = truth(expr()); need_(')'); a = stmt(); depth_--; n = mk(S_LOOP, NULL, a, NULL); n->c = c; n->line = line; return n;
	case W_DO: depth_++; a = stmt(); if (!word(W_WHILE)) die("'while' is missing after do", NULL); need_('('); c = truth(expr()); need_(')'); need_(';'); depth_--; n = mk(S_DO, NULL, a, NULL); n->c = c; return n;
	case W_FOR: { node *first = NULL, *step = NULL; q = &first; need_('('); enter(); if (istype()) declaration(&q); else { if (tok != ';') { *q = mk(S_EXPR, NULL, expr(), NULL); q = &(*q)->next; } need_(';'); } depth_++; c = tok == ';' ? NULL : truth(expr()); need_(';'); if (tok != ')') step = mk(S_EXPR, NULL, expr(), NULL); need_(')'); a = stmt(); depth_--; leave_(); n = mk(S_LOOP, NULL, a, step); n->c = c; n->line = line; *q = n; return mk(S_BLOCK, NULL, first, NULL); }
	case W_RETURN: n = mk(S_RET, NULL, NULL, NULL); if (tok != ';') { type *r = curf->t->of; if (r->k == T_VOID) { a = expr(); if (a->t->k != T_VOID) die("this function gives no value back", NULL); n->a = a; } else n->a = cast(expr(), r); } else if (curf->t->of->k != T_VOID) die("return needs a value here", NULL); need_(';'); return n;
	case W_BREAK: need_(';'); return mk(S_BREAK, NULL, NULL, NULL); case W_CONTINUE: need_(';'); return mk(S_CONT, NULL, NULL, NULL);
	case W_GOTO: n = mk(S_GOTO, NULL, NULL, NULL); if (tok != T_NAME) die("a label is missing here", NULL); n->v = labelled(tnm)->l; next(); need_(';'); return n;
	case W_SWITCH: { struct sw s; need_('('); c = arith(expr()); if (!isint(c->t)) die("this needs whole numbers", NULL); need_(')'); n = mk(S_SWITCH, NULL, NULL, NULL); n->c = c; s.up = sw_; s.n = n; sw_ = &s; n->a = stmt(); sw_ = s.up; return n; }
	case W_CASE: case W_DEFAULT: { node *k; if (!sw_) die("case outside of a switch", NULL); n = mk(S_CASE, NULL, NULL, NULL); n->v = nuser++; k = mk(S_CASE, NULL, NULL, sw_->n->b); k->v = n->v; if (w == W_CASE) k->c = number(constant(), &t_int); need_(':'); for (a = sw_->n->b; a; a = a->b) if (a->c ? k->c && k->c->v == a->c->v : !k->c) die("this case is there twice", NULL); sw_->n->b = k; if (tok == '}' || istype()) return n; a = stmt(); n = mk(S_BLOCK, NULL, n, NULL); n->a->next = a; return n; }
	case W_ELSE: die("else without if", NULL);
	}
	n = mk(S_EXPR, NULL, expr(), NULL); need_(';'); return n;
}
/* ---- the file ---- */
static int same(type *a, type *b) { sym *p, *q; if (a == b) return 1; if (a->k != b->k) return 0; if (a->k == T_PTR) return a->of->k == T_VOID || b->of->k == T_VOID || same(a->of, b->of); if (a->k == T_FUNC) { if (!same(a->of, b->of)) return 0; if (a->open || b->open) return 1; for (p = a->m, q = b->m; p && q; p = p->next, q = q->next) if (!same(p->t, q->t)) return 0; return p == q && a->vararg == b->vararg; } if (a->k == T_ARRAY) return same(a->of, b->of); if (a->k == T_STRUCT) return a->m == b->m; return a->uns == b->uns; }
static void outer(void)
{
	int st; type *b = base(&st); if (skip(';')) return;
	do {
		name *nm = NULL; sym *par = NULL, *s; type *t = declarator(b, &nm, &par); if (!nm) die("a name is missing here", NULL);
		if (st == W_TYPEDEF) { declare(nm, t, K_TYPE); continue; }
		s = nm->s; if (s && s->kind != (t->k == T_FUNC ? K_FUNC : K_VAR)) die("'@' is something else already", nm->s_);
		if (s && !same(s->t, t) && !(s->kind == K_FUNC && s->off == -1 && tok == '{')) die("'@' was declared differently before", nm->s_);
		if (t->k == T_FUNC) {
			if (!s || s->off == -1) { if (tok == '{' || !s) { s = declare(nm, t, K_FUNC); s->glob = 1; if (tok != '{' && nm->s_[0]) { sym *l; extern int libindex(const char *); int i = libindex(nm->s_); (void)l; if (i >= 0) s->off = -1, s->v = i, s->glob = 0; } } }
			if (tok == '{') {
				sym *p, *first = NULL, **q = &first; struct lab *l; int d; node *body; if (s->def) die("'@' is there twice", nm->s_); s->t = t; s->def = 0;
				begin_function(); enter(); cur = nm; curf = s; labs = NULL; sw_ = NULL; depth_ = 0; nuser = 0;
				for (p = t->m; p; p = p->next) { sym *v; if (!p->nm) die("a parameter needs a name", NULL); v = local(p->nm, p->t); v->par = 1; *q = v; q = &v->par_next; } d = line_; (void)d;
				next(); body = block(); leave_(); for (l = labs; l; l = l->next) if (!l->def) die("there is no label '@'", l->nm->s_);
				if (!strcmp(nm->s_, "main")) { node *z = mk(S_RET, NULL, number(0, &t_int), NULL); z->v = 1; body->next = z; }
				function(s, first, body); curf = NULL; if (!in || !in->plain) drop_trees(); return;
			}
			continue;
		}
		if (t->k == T_VOID) die("'@' cannot be void", nm->s_); if (!s) s = global(nm, t);
		if (tok == '=') { next(); if (s->def) die("'@' is there twice", nm->s_); t = sized(t); s->t = t; reserve(s, 0); initialise(s, t, 0, NULL); } else if (t->k == T_ARRAY && !t->open) s->t = t;
		if (s->t->k == T_ARRAY && s->t->open && st != W_EXTERN) die("'@' needs a size", nm->s_);
	} while (skip(','));
	need_(';'); if (!in || !in->plain) drop_trees();
}
void c_file(const char *path)
{
	u32 n; u32 room; char *b = whole(path, &n, &room); static u8 ready; if (!b) { file_ = NULL; die("cannot open @", path); } expect(n);
	if (!ready) { const char *w; int i = 1; ready = 1; for (w = words; *w; w += strlen(w) + 1, i++) intern(w, strlen(w))->kw = i; c_define("__PICOLINUX__"); c_define("__arm__"); c_define("__STDC__"); c_define("__inline=inline"); c_define("__volatile__=volatile"); }
	if (b[0] == '#' && b[1] == '!') b[0] = b[1] = '/';
	in = NULL; push_text(b, n, path, 1); in->base = b; in->room = room; next(); while (tok != T_EOF) { if (skip(';')) continue; outer(); }
}
