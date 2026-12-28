/* awk: a tree of the program, walked for each line. Numbers and their texts come from the C library in flash. */
#include "../user/pico.h"
#include "../build/libcidx.h"
#define ROM(name) (((void *const *)0x10148008)[LIB_##name])
#define FMT ((int (*)(char *, u32, const char *, ...))ROM(snprintf64))
#define TOD ((double (*)(const char *, char **))ROM(strtod64))
int compile(const char *re, char *out, int max, int ext, int fixed); const char *search(const char *re, const char *s, const char *bol, const char **end); extern u8 ic_;
struct v { double n; char *s; int t; };			/* t: 1 a number, 2 a text, 3 a text from outside that looks like a number */
struct cell { struct cell *next; struct v v; struct arr *a; char key[]; };
struct arr { struct cell *b[64]; };
struct n { struct n *next, *a, *b, *c; struct cell *var; double num; char *s; short op, local; };
struct fn { struct fn *next; char *name; struct n *body; int np; char *par[10]; };
enum { NUM_ = 256, STR_, RE_, NAME_, FUNC_, APP, INC, DEC, LE, GE, EQ, NE, AND, OR, SET, NOM, IN, KW };
enum { K_BEGIN = 1, K_END, K_function, K_if, K_else, K_while, K_for, K_do, K_break, K_continue, K_next, K_exit, K_return, K_delete, K_in, K_getline, K_print, K_printf };
static const char kws[] = "BEGIN\0END\0function\0if\0else\0while\0for\0do\0break\0continue\0next\0exit\0return\0delete\0in\0getline\0print\0printf\0";
static const char fns[] = "length\0substr\0index\0split\0sub\0gsub\0match\0sprintf\0int\0sqrt\0sin\0cos\0atan2\0exp\0log\0rand\0srand\0tolower\0toupper\0system\0close\0fflush\0";
enum { X_NUM = 1, X_STR, X_RE, X_VAR, X_FLD, X_ELEM, X_SET, X_COND, X_AND, X_OR, X_NOT, X_NEG, X_MATCH, X_NOM, X_CAT, X_BIN, X_INC, X_IN, X_CALL, X_USER, X_GET, X_GROUP, Y_EXPR, Y_PRINT, Y_PRINTF, Y_IF, Y_WHILE, Y_DO, Y_FOR, Y_FORIN, Y_BLOCK, Y_NEXT, Y_EXIT, Y_RET, Y_BRK, Y_CONT, Y_DEL };
struct rule { struct rule *next; struct n *pat, *pat2, *body; int kind, on; };
static struct rule *rules, **rq; static struct fn *funs; static struct arr *globals; static const char *P; static int tok, prev, nl, sub_, nopipe; static struct v tv; static char *tn;
static struct cell *NF, *NR, *FNR, *FS, *OFS, *ORS, *RS, *SUBSEP, *FILENAME, *RSTART, *RLENGTH;
static char *rec, *fld[200]; static int nf, split_, rebuilt; static struct cell **frame; static struct v retv; static int jump_, code_; static struct fn *cur;
static char **args; static int nargs, argi, infd; static u8 *ib; static u32 ip, in_, rseed;
static struct outs { char *name; int fd; } outs[8];
/* ---- memory ---- */
static void die(const char *m) { flush(); ofd = 2; pf("awk: %s\n", m); flush(); sys(NR_exit, 2); for (;;) ; }
static char *freed[12], *at, *end;
static char *get(u32 n)	/* sizes are powers of two; what is given back is used again */
{ u32 k = 0, s; char *p; n += 4; while (16u << k < n) k++; if (k > 11) { s = (n + 4095) & ~4095u; p = (char *)sys(NR_mmap2, 0, s, 3, 0x22, -1, 0); if (BADPTR(p)) die("out of memory"); *(u32 *)p = s; return p + 4; } if ((p = freed[k])) { freed[k] = *(char **)(p + 4); return p + 4; } s = 16u << k; if (at + s > end) { u32 r = s > 4096 ? s : 4096; at = (char *)sys(NR_mmap2, 0, r, 3, 0x22, -1, 0); if (BADPTR(at)) die("out of memory"); end = at + r; } p = at; at += s; *(u32 *)p = k; return p + 4; }
static void put(char *p) { u32 k; if (!p) return; p -= 4; k = *(u32 *)p; if (k > 11) sys(NR_munmap, p, k); else *(char **)(p + 4) = freed[k], freed[k] = p; }
static char *keep(const char *s, u32 n) { char *p = get(n + 1); memcpy(p, s, n); p[n] = 0; return p; }
static struct tmp { struct tmp *next; char *s; } *tmps;	/* texts of the statement at work */
static char *lend(char *s) { struct tmp *t = (struct tmp *)get(sizeof *t); t->next = tmps; t->s = s; tmps = t; return s; }
static void drop(struct tmp *to) { while (tmps != to) { struct tmp *t = tmps; tmps = t->next; put(t->s); put((char *)t); } }
static void *zero(u32 n) { return memset(get(n), 0, n); }
static struct cell *cell(struct arr *a, const char *k, int make) { u32 h = 0, l = strlen(k); const char *p; struct cell *c, **q; for (p = k; *p; p++) h = h * 31 + *p; for (q = &a->b[h & 63]; (c = *q); q = &c->next) if (!strcmp(c->key, k)) return c; if (!make) return NULL; c = zero(sizeof *c + l + 1); memcpy(c->key, k, l + 1); return *q = c; }
static void clear(struct arr *a) { int i; struct cell *c, *n; for (i = 0; i < 64; i++) { for (c = a->b[i]; c; c = n) n = c->next, put(c->v.s), put((char *)c); a->b[i] = NULL; } }
/* ---- values ---- */
static struct v num_(double n) { struct v v = { n, NULL, 1 }; return v; } static struct v str_(char *s) { struct v v = { 0, s, 2 }; return v; }
static int looks(const char *s, double *d) { char *e; while (*s == ' ' || *s == '\t' || *s == '\n') s++; *d = TOD(s, &e); if (e == s) return 0; while (*e == ' ' || *e == '\t' || *e == '\n') e++; return !*e; }
static struct v outside(char *s) { struct v v = str_(s); if (looks(s, &v.n)) v.t = 3; return v; }
static double N(struct v v) { return v.t & 1 ? v.n : v.t ? TOD(v.s, NULL) : 0; }
static char *S(struct v v) { char b[40]; if (v.t & 2) return v.s; if (!v.t) return (char *)""; if (v.n == (double)(int)v.n) FMT(b, 40, "%d", (int)v.n); else if (v.n > -1e16 && v.n < 1e16 && v.n == (double)(long long)v.n) FMT(b, 40, "%.0f", v.n); else FMT(b, 40, "%.6g", v.n); return lend(keep(b, strlen(b))); }
static int T(struct v v) { return v.t == 1 || v.t == 3 ? v.n != 0 : v.t && *v.s; }
static void assign(struct cell *c, struct v v) { char *o = c->v.s; if (v.t & 2) v.s = keep(v.s, strlen(v.s)); else v.s = NULL; c->v = v; put(o); }
/* ---- fields ---- */
static void split(void) { char *s; const char *fs = S(FS->v); int i; if (split_) return; split_ = 1; for (i = 1; i <= nf; i++) put(fld[i]); nf = 0; s = rec;
	if (!strcmp(fs, " ")) { for (;;) { char *e; while (*s == ' ' || *s == '\t' || *s == '\n') s++; if (!*s || nf == 199) break; for (e = s; *e && *e != ' ' && *e != '\t' && *e != '\n'; e++) ; fld[++nf] = keep(s, e - s); s = e; } }
	else if (*s) { char re[400]; int one = strlen(fs) == 1; if (!one) compile(fs, re, 380, 1, 0); for (;;) { const char *m, *e; if (one) { m = strchr(s, *fs); e = m + 1; } else { m = search(re, s, s, &e); while (m && e == m && *m) m = search(re, m + 1, s, &e); if (m && e == m) m = NULL; } if (!m || nf == 198) { fld[++nf] = keep(s, strlen(s)); break; } fld[++nf] = keep(s, m - s); s = (char *)e; } }
	assign(NF, num_(nf)); }
static void join(void) { u32 n = 1; int i; char *b, *p; const char *o = S(OFS->v); u32 l = strlen(o); if (!rebuilt) return; rebuilt = 0; for (i = 1; i <= nf; i++) n += strlen(fld[i]) + l; b = p = get(n); for (i = 1; i <= nf; i++) { if (i > 1) memcpy(p, o, l), p += l; memcpy(p, fld[i], strlen(fld[i])); p += strlen(fld[i]); } *p = 0; put(rec); rec = b; }
static void record(char *s) { put(rec); rec = s; split_ = rebuilt = 0; }
static struct v field(int i) { if (!i) { join(); return outside(rec); } split(); if (i < 0) die("a field below 0"); return i <= nf ? outside(fld[i]) : str_((char *)""); }
static void fields(int n) { split(); if (n > 199) die("too many fields"); while (nf < n) fld[++nf] = keep("", 0); while (nf > n) put(fld[nf--]); rebuilt = 1; assign(NF, num_(nf)); }
static void setfield(int i, struct v v) { char *s = S(v); s = keep(s, strlen(s)); if (!i) { record(s); return; } split(); if (i > nf) fields(i); put(fld[i]); fld[i] = s; rebuilt = 1; }
static char *line(int fd, u8 *b, u32 *p, u32 *n)	/* the next record */
{ u32 l = 0, room = 60; char *s = get(room + 4); const char *rs = S(RS->v); int sep = *rs ? *rs : '\n', para = !*rs, any = 0; for (;;) { int c; if (*p == *n) { long r = sys(NR_read, fd, b, 1024); if (r <= 0) { if (!any) { put(s); return NULL; } break; } *n = r; *p = 0; } c = b[(*p)++]; if (para && c == '\n' && !l) continue; any = 1; if (c == sep) { if (!para) break; if (l && s[l - 1] == '\n') { l--; break; } } if (l == room) { char *q; room *= 2; q = get(room + 4); memcpy(q, s, l); put(s); s = q; } s[l++] = c; } if (para && l && s[l - 1] == '\n') l--; s[l] = 0; return s; }
static char *nextline(void)
{ char *s, *e; for (;;) { if (infd < 0) { for (;;) { if (argi >= nargs) { if (argi > nargs) return NULL; argi = nargs + 1; infd = 0; break; } s = args[argi++]; if ((e = strchr(s, '=')) && e > s && !strchr(s, '/')) { *e = 0; assign(cell(globals, s, 1), outside(e + 1)); if (argi >= nargs && !in_ && infd == -1) argi = nargs; continue; } infd = !strcmp(s, "-") ? 0 : (int)sys(NR_open, s, 0, 0); if (infd < 0) { fail(s, infd); code_ = 2; infd = -1; if (argi >= nargs) return NULL; continue; } assign(FILENAME, str_(s)); if (argi >= nargs) argi = nargs + 1; break; } ip = in_ = 0; assign(FNR, num_(0)); }
	if ((s = line(infd, ib, &ip, &in_))) { assign(NR, num_(N(NR->v) + 1)); assign(FNR, num_(N(FNR->v) + 1)); return s; } if (infd > 0) sys(NR_close, infd); infd = -1; if (argi > nargs) return NULL; } }
/* ---- words ---- */
static int alpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; } static int dig(int c) { return c >= '0' && c <= '9'; }
static int lst(const char *l, const char *s) { int i = 1; for (; *l; l += strlen(l) + 1, i++) if (!strcmp(l, s)) return i; return 0; }
static void next(void)
{
	char b[1000]; u32 n = 0; int c; prev = tok; nl = 0;
	for (;;) { while (*P == ' ' || *P == '\t' || *P == '\r') P++; if (*P == '#') while (*P && *P != '\n') P++; if (*P == '\\' && P[1] == '\n') { P += 2; continue; } break; }
	c = *P; if (!c) { tok = 0; return; } P++;
	if (dig(c) || (c == '.' && dig(*P))) { char *e; tv = num_(TOD(P - 1, &e)); P = e; tok = NUM_; return; }
	if (alpha(c)) { do b[n++] = c, c = *P++; while ((alpha(c) || dig(c)) && n < 60); P--; b[n] = 0; if ((sub_ = lst(kws, b))) { tok = sub_ == K_in ? IN : KW; return; } if (!strcmp(b, "func")) { tok = KW; sub_ = K_function; return; } tn = keep(b, n); if ((sub_ = lst(fns, b))) { tok = FUNC_; return; } tok = NAME_; return; }
	if (c == '"') { while ((c = *P) && c != '"') { P++; if (c == '\\' && *P) { if (*P == '/' || *P == '"') c = *P++; else if (*P == '\n') { P++; continue; } else { const char *q = P - 1; int x = '\\'; if (strchr("ntr\\abfv0123456789e", *P)) { q = P; q = escape(q, &x); P = q; c = x; } } } if (n < 998) b[n++] = c; } if (!c) die("a text has no end"); P++; tv = str_(keep(b, n)); tok = STR_; return; }
	tok = c; if (c == '\n') return;
	{ static const char two[] = "++--<=>===!=&&||+=-=*=/=%=^=!~**"; static const short tk[] = { INC, DEC, LE, GE, EQ, NE, AND, OR, SET, SET, SET, SET, SET, SET, NOM, '^' }; int i; for (i = 0; two[i * 2]; i++) if (two[i * 2] == c && two[i * 2 + 1] == *P) { P++; tok = tk[i]; sub_ = c; return; } if (c == '>' && *P == '>') P++, tok = APP; else if (c == '=') tok = SET, sub_ = 0; }
}
static void regex(void) { char b[400]; u32 n = 0; int cls = 0; const char *s = P; if (tok == SET) b[n++] = '='; for (; *P && (*P != '/' || cls); P++) { if (*P == '\n') die("a pattern has no end"); if (*P == '\\' && P[1] == '/') P++; else if (*P == '\\' && P[1]) b[n++] = *P++; else if (*P == '[') cls = 1; else if (*P == ']' && P > s + 1) cls = 0; if (n < 380) b[n++] = *P; } if (!*P) die("a pattern has no end"); P++; tv = str_(keep(b, n)); tok = RE_; }
static void bad_(void) { int l = 1; const char *q = P; char m[40]; (void)q; (void)l; memcpy(m, "this program is wrong near: ", 28); flush(); ofd = 2; pf("awk: %s", m[0] ? "the program is wrong before: " : ""); for (l = 0; l < 30 && P[l] && P[l] != '\n'; l++) pc(P[l]); pc('\n'); flush(); sys(NR_exit, 2); }
static void want(int t) { if (tok != t) bad_(); next(); } static void lines(void) { while (tok == '\n' || tok == ';') next(); } static void blank(void) { while (tok == '\n') next(); }
/* ---- the tree ---- */
static struct n *nd(int op, struct n *a, struct n *b) { struct n *n = zero(sizeof *n); n->op = op; n->a = a; n->b = b; n->local = -1; return n; }
static struct n *expr(void), *stmt(void), *cat(void); static int noin, nogt;
static struct n *list(int end_) { struct n *f = NULL, **q = &f; blank(); while (tok != end_) { *q = expr(); q = &(*q)->next; blank(); if (tok != ',') break; next(); blank(); } want(end_); return f; }
static struct n *variable(char *nm) { struct n *n = nd(X_VAR, NULL, NULL); int i; n->s = nm; if (cur) for (i = 0; i < cur->np; i++) if (!strcmp(cur->par[i], nm)) { n->local = i; return n; } n->var = cell(globals, nm, 1); return n; }
static struct n *atom(void)
{
	struct n *n; char *nm; int k;
	if (tok == '/' || (tok == SET && sub_ == '/')) { regex(); n = nd(X_RE, NULL, NULL); n->s = get(400); if (compile(tv.s, n->s, 380, 1, 0)) die("cannot use this pattern"); next(); return n; }
	switch (tok) {
	case NUM_: n = nd(X_NUM, NULL, NULL); n->num = tv.n; next(); return n; case STR_: n = nd(X_STR, NULL, NULL); n->s = tv.s; next(); return n;
	case '$': next(); if (tok == INC || tok == DEC) { int d = tok == INC ? 1 : -1; next(); n = nd(X_INC, atom(), NULL); n->num = d; return nd(X_FLD, n, NULL); } if (tok == '-') { next(); return nd(X_FLD, nd(X_NEG, atom(), NULL), NULL); } return nd(X_FLD, atom(), NULL);
	case '(': { int a = noin, b = nogt; noin = nogt = 0; next(); n = expr(); if (tok == ',') { struct n **q = &n->next; while (tok == ',') { next(); *q = expr(); q = &(*q)->next; } want(')'); if (tok == IN) { next(); n = nd(X_IN, n, NULL); n->b = variable(tn); want(NAME_); } else { n = nd(X_GROUP, n, NULL); } noin = a; nogt = b; return n; } want(')'); noin = a; nogt = b; return nd(X_GROUP, n, NULL); }
	case FUNC_: k = sub_; next(); n = nd(X_CALL, NULL, NULL); n->num = k; if (tok == '(') { int a = noin, b = nogt; noin = nogt = 0; next(); n->a = list(')'); noin = a; nogt = b; } else if (k != 1) bad_(); return n;
	case KW: if (sub_ == K_getline) { next(); n = nd(X_GET, NULL, NULL); if (tok == NAME_ || tok == '$') n->a = atom(); if (tok == '<') { next(); n->b = atom(); } return n; } bad_();
	case NAME_: nm = tn; k = *P == '('; next(); if (k) { int a = noin, b = nogt; noin = nogt = 0; next(); n = nd(X_USER, list(')'), NULL); n->s = nm; noin = a; nogt = b; return n; } n = variable(nm); if (tok == '[') { int a = noin, b = nogt; noin = nogt = 0; next(); n = nd(X_ELEM, n, list(']')); noin = a; nogt = b; } return n;
	}
	bad_(); return NULL;
}
static int isl(struct n *n) { return n->op == X_VAR || n->op == X_FLD || n->op == X_ELEM; }
static struct n *post(void) { struct n *n; if (tok == INC || tok == DEC) { int d = tok == INC ? 1 : -1; next(); n = nd(X_INC, atom(), NULL); n->num = d; return n; } n = atom(); if ((tok == INC || tok == DEC) && isl(n)) { n = nd(X_INC, n, NULL); n->num = tok == INC ? 1 : -1; n->local = 1; next(); } return n; }
static struct n *bin(int op, struct n *a, struct n *b) { struct n *n = nd(X_BIN, a, b); n->local = op; return n; }
static struct n *power(void);
static struct n *unary(void) { if (tok == '!') { next(); return nd(X_NOT, unary(), NULL); } if (tok == '-') { next(); return nd(X_NEG, unary(), NULL); } if (tok == '+') { next(); return bin('+', nd(X_NUM, NULL, NULL), unary()); } return power(); }
static struct n *power(void) { struct n *n = post(); if (tok == '^') { next(); n = bin('^', n, unary()); } return n; }
static struct n *mul(void) { struct n *n = unary(); while (tok == '*' || tok == '/' || tok == '%') { int o = tok; next(); n = bin(o, n, unary()); } return n; }
static struct n *sum(void) { struct n *n = mul(); while (tok == '+' || tok == '-') { int o = tok; next(); n = bin(o, n, mul()); } return n; }
static struct n *cat(void) { struct n *n = sum(); while (tok == NUM_ || tok == STR_ || tok == '$' || tok == '(' || tok == FUNC_ || tok == NAME_ || tok == '!' || tok == INC || tok == DEC) n = nd(X_CAT, n, sum()); return n; }
static struct n *rel(void) { struct n *n = cat(); if (tok == '<' || tok == LE || tok == EQ || tok == NE || tok == GE || (tok == '>' && !nogt)) { int o = tok; next(); n = bin(o, n, cat()); } return n; }
static struct n *mat(void) { struct n *n = rel(); while (tok == '~' || tok == NOM) { int o = tok; next(); n = nd(X_MATCH, n, rel()); if (o == NOM) n = nd(X_NOT, n, NULL); } return n; }
static struct n *inn(void) { struct n *n = mat(); while (tok == IN && !noin) { next(); n = nd(X_IN, n, variable(tn)); want(NAME_); } return n; }
static struct n *land(void) { struct n *n = inn(); while (tok == AND) { next(); blank(); n = nd(X_AND, n, inn()); } return n; }
static struct n *lor(void) { struct n *n = land(); while (tok == OR) { next(); blank(); n = nd(X_OR, n, land()); } return n; }
static struct n *expr(void) { struct n *n = lor(); if (tok == '?') { struct n *m; next(); blank(); m = nd(X_COND, n, expr()); blank(); want(':'); blank(); m->c = expr(); return m; } if (tok == SET && isl(n)) { int o = sub_; next(); blank(); n = nd(X_SET, n, expr()); n->local = o; } return n; }
static struct n *block(void) { struct n *f = NULL, **q = &f; want('{'); lines(); while (tok != '}') { if (!tok) bad_(); *q = stmt(); q = &(*q)->next; lines(); } next(); return nd(Y_BLOCK, f, NULL); }
static struct n *simple(void)
{
	struct n *n; if (tok == KW && (sub_ == K_print || sub_ == K_printf)) {
		n = nd(sub_ == K_print ? Y_PRINT : Y_PRINTF, NULL, NULL); next(); nogt = 1; if (tok != '\n' && tok != ';' && tok != '}' && tok != '>' && tok != APP && tok != '|' && tok) { struct n **q = &n->a; for (;;) { *q = expr(); q = &(*q)->next; if (tok != ',') break; next(); blank(); } if (n->a->op == X_GROUP && !n->a->next && n->a->a) n->a = n->a->a; } nogt = 0;
		if (tok == '>' || tok == APP) { n->local = tok; next(); n->b = cat(); } else if (tok == '|') die("print | is not here: use the shell after awk"); return n; }
	if (tok == KW && sub_ == K_delete) { next(); n = nd(Y_DEL, atom(), NULL); return n; } return nd(Y_EXPR, expr(), NULL);
}
static struct n *body(void) { blank(); if (tok == ';') { next(); return nd(Y_BLOCK, NULL, NULL); } return stmt(); }
static struct n *stmt(void)
{
	struct n *n, *e; int k = tok == KW ? sub_ : 0; if (tok == '{') return block();
	switch (k) {
	case K_if: next(); want('('); e = expr(); want(')'); n = nd(Y_IF, e, body()); { const char *q; int kt = tok, ks = sub_; char *kn = tn; struct v kv = tv; q = P; while (tok == ';' || tok == '\n') next(); if (tok == KW && sub_ == K_else) { next(); n->c = body(); } else P = q, tok = kt, sub_ = ks, tn = kn, tv = kv; } return n;
	case K_while: next(); want('('); e = expr(); want(')'); if (tok == ';') { next(); return nd(Y_WHILE, e, NULL); } return nd(Y_WHILE, e, body()); case K_do: next(); n = nd(Y_DO, NULL, NULL); n->b = body(); lines(); if (tok != KW || sub_ != K_while) bad_(); next(); want('('); n->a = expr(); want(')'); return n;
	case K_for: next(); want('('); if (tok == NAME_) { const char *q = P; char *nm = tn; next(); if (tok == IN) { next(); n = nd(Y_FORIN, variable(nm), NULL); n->c = variable(tn); want(NAME_); if (tok == ')') { next(); n->b = body(); return n; } bad_(); } P = q; tok = NAME_; tn = nm; } n = nd(Y_FOR, NULL, NULL); { struct n *w = nd(Y_BLOCK, NULL, NULL); if (tok != ';') w->a = simple(); want(';'); blank(); if (tok != ';') n->a = expr(); want(';'); blank(); if (tok != ')') n->c = simple(); want(')'); if (tok == ';') next(); else n->b = body(); if (w->a) { w->a->next = n; return w; } return n; }
	case K_break: next(); return nd(Y_BRK, NULL, NULL); case K_continue: next(); return nd(Y_CONT, NULL, NULL); case K_next: next(); return nd(Y_NEXT, NULL, NULL); case K_exit: case K_return: next(); n = nd(k == K_exit ? Y_EXIT : Y_RET, NULL, NULL); if (tok != ';' && tok != '\n' && tok != '}' && tok) n->a = expr(); return n;
	}
	return simple();
}
static void program(void)
{
	next(); lines(); while (tok) {
		if (tok == KW && sub_ == K_function) { struct fn *f = zero(sizeof *f); next(); f->name = tn; if (tok != NAME_ && tok != FUNC_) bad_(); next(); want('('); while (tok == NAME_) { if (f->np == 10) die("at most 10 parameters"); f->par[f->np++] = tn; next(); if (tok == ',') next(), blank(); } want(')'); blank(); f->next = funs; funs = f; cur = f; f->body = block(); cur = NULL; }
		else { struct rule *r = zero(sizeof *r); *rq = r; rq = &r->next; if (tok == KW && (sub_ == K_BEGIN || sub_ == K_END)) r->kind = sub_, next(); else if (tok != '{') { r->pat = expr(); if (tok == ',') next(), blank(), r->pat2 = expr(); } if (tok == '{') r->body = block(); else if (r->kind) bad_(); }
		lines(); }
}
/* ---- walking ---- */
static struct v ev(struct n *n); static void run_(struct n *n); static int depth;
static struct cell *slot(struct n *n) { return n->local >= 0 ? frame[n->local] : n->var; }
static struct arr *array(struct n *n) { struct cell *c = slot(n); if (!c->a) c->a = zero(sizeof(struct arr)); return c->a; }
static char *key(struct n *n) { char *s = S(ev(n)); for (n = n->next; n; n = n->next) { char *t = S(ev(n)), *p, *u = S(SUBSEP->v); u32 a = strlen(s), b = strlen(u), c = strlen(t); p = lend(get(a + b + c + 1)); memcpy(p, s, a); memcpy(p + a, u, b); memcpy(p + a + b, t, c + 1); s = p; } return s; }
static struct v read_(struct n *n) { if (n->op == X_VAR) { if (n->var == NF) split(); return slot(n)->v; } if (n->op == X_FLD) return field((int)N(ev(n->a))); return cell(array(n->a), key(n->b), 1)->v; }
static void into(struct n *n, struct v v) { if (n->op == X_FLD) { setfield((int)N(ev(n->a)), v); return; } if (n->op == X_VAR && n->var == NF) { fields((int)N(v)); return; } if (n->op == X_GROUP) die("this cannot be given a value"); assign(n->op == X_VAR ? slot(n) : cell(array(n->a), key(n->b), 1), v); }
static double calc(int o, double a, double b) { switch (o) { case '+': return a + b; case '-': return a - b; case '*': return a * b; case '/': if (b == 0) die("division by zero"); return a / b; case '%': if (b == 0) die("division by zero"); { double q = a / b; if (q > -2e9 && q < 2e9) return a - (double)(int)q * b; return 0; } case '^': { int k = (int)b, m = k < 0 ? -k : k; double r = 1, x = a; if (b != (double)k) return ((float (*)(float, float))ROM(powf))(a, b); for (; m; m >>= 1, x *= x) if (m & 1) r *= x; return k < 0 ? 1 / r : r; } } return 0; }
static const char *pattern(struct n *n, char *b) { if (n->op == X_RE) return n->s; if (compile(S(ev(n)), b, 380, 1, 0)) die("cannot use this pattern"); return b; }
static char *format(struct n *a)	/* printf */
{
	const char *f = S(ev(a)); u32 n = 0, room = 124; char *o = get(room), sp[24], b[64]; a = a->next;
#define ROOM(x) while (n + (x) + 1 > room) { char *q = get(room * 2); memcpy(q, o, n); put(o); o = q; room *= 2; }
	while (*f) {
		int k = 0, w; if (*f != '%') { ROOM(1) o[n++] = *f++; continue; } if (f[1] == '%') { ROOM(1) o[n++] = '%'; f += 2; continue; }
		sp[k++] = *f++; while (*f && strchr("-+ #0123456789.*lh", *f)) { if (*f == '*') { char t[12]; FMT(t, 12, "%d", a ? (int)N(ev(a)) : 0); if (a) a = a->next; for (w = 0; t[w] && k < 18; ) sp[k++] = t[w++]; } else if (*f != 'l' && *f != 'h' && k < 18) sp[k++] = *f; f++; } sp[k] = *f; sp[k + 1] = 0; if (!*f) break;
		{ struct v v = a ? ev(a) : str_((char *)""); if (a) a = a->next; else if (0) {} if (*f == 'i') sp[k] = 'd'; if (strchr("dioxXu", *f)) { double d = N(v); if ((d > 4294967295. || d < -2147483648.) && strchr("di", sp[k])) { sp[k] = '.'; sp[k + 1] = '0'; sp[k + 2] = 'f'; sp[k + 3] = 0; w = FMT(b, 64, sp, (double)(d > -9e15 && d < 9e15 ? (long long)d : 0) + (d > -9e15 && d < 9e15 ? 0 : d)); } else w = FMT(b, 64, sp, d > 2147483647. ? (int)(u32)d : (int)d); ROOM(w) if (w < 64) memcpy(o + n, b, w); n += w; } else if (strchr("feEgGF", *f)) { w = FMT(NULL, 0, sp, N(v)); ROOM(w + 1) FMT(o + n, w + 1, sp, N(v)); n += w; } else if (*f == 'c') { ROOM(1) if (v.t != 2) o[n++] = (int)N(v); else if (*S(v)) o[n++] = *S(v); } else if (*f == 's') { char *s = S(v); w = FMT(NULL, 0, sp, s); ROOM(w + 1) FMT(o + n, w + 1, sp, s); n += w; } else { ROOM((u32)k + 1) memcpy(o + n, sp, k + 1); n += k + 1; } f++; }
	}
	o[n] = 0; return o;
}
static int file(const char *nm, int how) { int i; for (i = 0; i < 8 && outs[i].name; i++) if (!strcmp(outs[i].name, nm)) return outs[i].fd; if (i == 8) die("too many files"); outs[i].name = keep(nm, strlen(nm)); if (!strcmp(nm, "/dev/stderr")) return outs[i].fd = 2; if (!strcmp(nm, "/dev/stdout")) return outs[i].fd = 1; if ((outs[i].fd = sys(NR_open, nm, how == '<' ? 0 : how == APP ? 02101 : 01101, 0644)) < 0) { if (how == '<') { put(outs[i].name); outs[i].name = NULL; return -1; } fail(nm, outs[i].fd); sys(NR_exit, 2); } return outs[i].fd; }
static struct v replace(struct n *a, int all) { char b[400]; const char *re = pattern(a, b), *with = S(ev(a->next)), *s, *m, *e, *bol; struct n z, *t = a->next->next; char *src, *o; u32 n = 0, room = 60; int hits = 0; if (!t) { memset(&z, 0, sizeof z); z.op = X_FLD; z.a = nd(X_NUM, NULL, NULL); t = &z; } src = S(read_(t)); src = lend(keep(src, strlen(src))); s = bol = src; o = get(room);
	while ((m = search(re, s, bol, &e))) { const char *w; hits++; ROOM((u32)(m - s) + 1) memcpy(o + n, s, m - s); n += m - s; for (w = with; *w; w++) { if (*w == '\\' && w[1] == '&') { w++; ROOM(1) o[n++] = '&'; } else if (*w == '&') { ROOM((u32)(e - m) + 1) memcpy(o + n, m, e - m); n += e - m; } else { if (*w == '\\' && w[1] == '\\') w++; ROOM(1) o[n++] = *w; } } if (e == m) { if (!*m) { s = m; break; } ROOM(1) o[n++] = *m; s = m + 1; } else { s = e; if (!*s) break; } if (!all) break; }
	{ u32 l = strlen(s); ROOM(l + 1) memcpy(o + n, s, l + 1); } if (hits) into(t, str_(o)); put(o); return num_(hits); }
static int count_(struct arr *a) { int i, n = 0; struct cell *c; for (i = 0; i < 64; i++) for (c = a->b[i]; c; c = c->next) n++; return n; }
static struct v builtin(int k, struct n *a)
{
	if (!a && k != 1 && k != 16 && k != 17 && k != 22) die("a function needs an argument");
	switch (k) {
	case 1: if (a && a->op == X_VAR && slot(a)->a) return num_(count_(slot(a)->a)); return num_(strlen(a ? S(ev(a)) : S(field(0))));
	case 2: { char *s = S(ev(a)); int l = strlen(s), m = (int)(N(ev(a->next)) + (N(ev(a->next)) < 0 ? -.5 : .5)), n = a->next->next ? (int)(N(ev(a->next->next)) + .5) : l + 1 + (m < 0 ? -m : 0), e = m + n; if (m < 1) m = 1; if (e > l + 1) e = l + 1; return e > m ? str_(lend(keep(s + m - 1, e - m))) : str_((char *)""); }
	case 3: { char *s = S(ev(a)), *p = strstr(s, S(ev(a->next))); return num_(p ? p - s + 1 : 0); }
	case 4: { char *s = S(ev(a)), b[400]; const char *fs; struct arr *r; struct n *f = a->next->next; int n = 0, blank_, one; char kb[12]; s = lend(keep(s, strlen(s))); fs = f ? f->op == X_RE ? NULL : S(ev(f)) : S(FS->v); r = array(a->next); clear(r); blank_ = fs && !strcmp(fs, " "); one = fs && strlen(fs) == 1; if (fs && !one) { compile(fs, b, 380, 1, 0); }
		if (!blank_ && !*s) return num_(0); for (;;) { const char *m, *e; if (blank_) { while (*s == ' ' || *s == '\t' || *s == '\n') s++; if (!*s) break; for (m = s; *m && *m != ' ' && *m != '\t' && *m != '\n'; m++) ; e = m; } else if (one) { m = strchr(s, *fs); e = m + 1; } else { const char *re = fs ? b : f->s; m = search(re, s, s, &e); while (m && e == m && *m) m = search(re, m + 1, s, &e); if (m && e == m) m = NULL; } FMT(kb, 12, "%d", ++n); { u32 l = m ? (u32)(m - s) : strlen(s); assign(cell(r, kb, 1), outside(lend(keep(s, l)))); } if (!m) break; s = (char *)e; } return num_(n); }
	case 5: return replace(a, 0); case 6: return replace(a, 1);
	case 7: { char b[400]; char *s = S(ev(a)); const char *e, *m = search(pattern(a->next, b), s, s, &e); assign(RSTART, num_(m ? m - s + 1 : 0)); assign(RLENGTH, num_(m ? e - m : -1)); return RSTART->v; }
	case 8: return str_(lend(format(a))); case 9: { double d = N(ev(a)); return num_(d > -9e15 && d < 9e15 ? (double)(long long)d : d); }
	case 10: case 11: case 12: case 14: case 15: { float x = N(ev(a)); float (*f)(float) = k == 10 ? ROM(sqrtf) : k == 11 ? ROM(sinf) : k == 12 ? ROM(cosf) : k == 14 ? ROM(expf) : ROM(logf); return num_(f(x)); } case 13: return num_(((float (*)(float, float))ROM(atan2f))(N(ev(a)), N(ev(a->next))));
	case 16: rseed = rseed * 1103515245u + 12345; return num_((rseed >> 8 & 0xffffff) / 16777216.); case 17: { u32 o = rseed; struct ts t; if (a) rseed = (u32)N(ev(a)); else sys(NR_clock_gettime, 0, &t), rseed = t.s; return num_(o); }
	case 18: case 19: { char *s = S(ev(a)), *p; s = lend(keep(s, strlen(s))); for (p = s; *p; p++) if (k == 18 ? *p >= 'A' && *p <= 'Z' : *p >= 'a' && *p <= 'z') *p ^= 32; return str_(s); }
	case 20: { char *v[] = { (char *)"sh", (char *)"-c", S(ev(a)), NULL }; flush(); return num_(run(v)); }
	case 21: { char *s = S(ev(a)); int i; flush(); for (i = 0; i < 8 && outs[i].name; i++) if (!strcmp(outs[i].name, s)) { if (outs[i].fd > 2) sys(NR_close, outs[i].fd); put(outs[i].name); for (; i < 7; i++) outs[i] = outs[i + 1]; outs[7].name = NULL; return num_(0); } return num_(-1); }
	}
	flush(); return num_(0);
}
static struct v user(struct n *n)
{
	struct fn *f; struct cell *fr[10], **old = frame; struct n *a; int i, mine[10]; struct v r; for (f = funs; f; f = f->next) if (!strcmp(f->name, n->s)) break; if (!f) { flush(); ofd = 2; pf("awk: there is no function %s\n", n->s); flush(); sys(NR_exit, 2); }
	if (++depth > 40) die("functions call each other too deep");
	for (i = 0, a = n->a; i < f->np; i++) { mine[i] = 1; if (a && a->op == X_VAR && (slot(a)->a || !slot(a)->v.t)) { array(a); fr[i] = slot(a); mine[i] = 0; } else { fr[i] = zero(sizeof(struct cell) + 1); if (a) assign(fr[i], ev(a)); } if (a) a = a->next; }
	/* a variable without a value is lent like an array; it gets its own cell when it is one */
	frame = fr; retv = num_(0); retv.t = 0; run_(f->body); frame = old; if (jump_ == Y_RET) jump_ = 0; r = retv; retv.s = NULL; retv.t = 0; if (r.t & 2) lend(r.s);
	for (i = 0; i < f->np; i++) if (mine[i]) { if (fr[i]->a) clear(fr[i]->a), put((char *)fr[i]->a); put(fr[i]->v.s); put((char *)fr[i]); } depth--; return r;
}
static struct v ev(struct n *n)
{
	struct v a, b; switch (n->op) {
	case X_NUM: return num_(n->num); case X_STR: return str_(n->s); case X_RE: { const char *e; char *s = S(field(0)); return num_(search(n->s, s, s, &e) != NULL); } case X_VAR: case X_FLD: case X_ELEM: return read_(n); case X_GROUP: return ev(n->a);
	case X_SET: b = ev(n->b); if (n->local) b = num_(calc(n->local, N(read_(n->a)), N(b))); else if (b.t & 2) { int t = b.t; double d = b.n; b = str_(lend(keep(b.s, strlen(b.s)))); b.t = t; b.n = d; } into(n->a, b); return b;
	case X_COND: return ev(T(ev(n->a)) ? n->b : n->c); case X_AND: return num_(T(ev(n->a)) && T(ev(n->b))); case X_OR: return num_(T(ev(n->a)) || T(ev(n->b))); case X_NOT: return num_(!T(ev(n->a))); case X_NEG: return num_(-N(ev(n->a)));
	case X_MATCH: { char r[400]; const char *e, *p; char *s = S(ev(n->a)); s = lend(keep(s, strlen(s))); p = pattern(n->b, r); return num_(search(p, s, s, &e) != NULL); }
	case X_CAT: { char *s, *t, *p; u32 l, m; s = S(ev(n->a)); s = lend(keep(s, strlen(s))); t = S(ev(n->b)); l = strlen(s); m = strlen(t); p = lend(get(l + m + 1)); memcpy(p, s, l); memcpy(p + l, t, m + 1); return str_(p); }
	case X_BIN: a = ev(n->a); if (a.t & 2 && n->b->op != X_NUM && n->b->op != X_STR) { int t = a.t; double d = a.n; a = str_(lend(keep(a.s, strlen(a.s)))); a.t = t; a.n = d; } b = ev(n->b); if (n->local < 256 && n->local != '<' && n->local != '>') return num_(calc(n->local, N(a), N(b)));
		{ double c; if (a.t != 2 && b.t != 2) { double x = N(a), y = N(b); c = x < y ? -1 : x > y; } else c = strcmp(S(a), S(b)); return num_(n->local == '<' ? c < 0 : n->local == '>' ? c > 0 : n->local == LE ? c <= 0 : n->local == GE ? c >= 0 : n->local == EQ ? c == 0 : c != 0); }
	case X_INC: { double x = N(read_(n->a)); into(n->a, num_(x + n->num)); return num_(n->local == 1 ? x : x + n->num); }
	case X_IN: return num_(cell(array(n->b), key(n->a), 0) != NULL); case X_CALL: return builtin((int)n->num, n->a); case X_USER: return user(n);
	case X_GET: { char *s; if (n->b) { static u8 *gb; static u32 gp, gn; static int gf = -1; int fd = file(S(ev(n->b)), '<'); if (fd < 0) return num_(-1); if (!gb) gb = (u8 *)get(1024); if (fd != gf) gf = fd, gp = gn = 0; if (!(s = line(fd, gb, &gp, &gn))) return num_(0); } else if (!(s = nextline())) return num_(0); if (n->a) into(n->a, outside(s)), put(s); else record(s); return num_(1); }
	}
	return num_(0);
}
static void out(struct n *n, const char *s, const char *e) { if (!n->b) { ps(s); ps(e); return; } flush(); { int fd = file(S(ev(n->b)), n->local); sys(NR_write, fd, s, strlen(s)); sys(NR_write, fd, e, strlen(e)); } }
static void run_(struct n *n)
{
	for (; n && !jump_; n = n->next) {
		struct tmp *m = tmps;
		switch (n->op) {
		case Y_EXPR: ev(n->a); break; case Y_BLOCK: run_(n->a); break; case Y_IF: { int t = T(ev(n->a)); drop(m); if (t) run_(n->b); else run_(n->c); break; }
		case Y_WHILE: for (;;) { int t = T(ev(n->a)); drop(m); if (!t) break; run_(n->b); if (jump_ == Y_BRK) { jump_ = 0; break; } if (jump_ == Y_CONT) jump_ = 0; if (jump_) break; } break;
		case Y_DO: for (;;) { int t; run_(n->b); if (jump_ == Y_BRK) { jump_ = 0; break; } if (jump_ == Y_CONT) jump_ = 0; if (jump_) break; t = T(ev(n->a)); drop(m); if (!t) break; } break;
		case Y_FOR: for (;;) { int t = n->a ? T(ev(n->a)) : 1; drop(m); if (!t) break; run_(n->b); if (jump_ == Y_BRK) { jump_ = 0; break; } if (jump_ == Y_CONT) jump_ = 0; if (jump_) break; run_(n->c); } break;
		case Y_FORIN: { struct arr *a = array(n->c); int c = count_(a), i = 0, k; char **ks = (char **)get(4 * c + 4); struct cell *q; for (k = 0; k < 64; k++) for (q = a->b[k]; q; q = q->next) ks[i++] = keep(q->key, strlen(q->key)); for (i = 0; i < c; i++) { if (!jump_ && cell(a, ks[i], 0)) { into(n->a, outside(ks[i])); run_(n->b); if (jump_ == Y_CONT) jump_ = 0; } put(ks[i]); } if (jump_ == Y_BRK) jump_ = 0; put((char *)ks); break; }
		case Y_PRINT: { struct n *a = n->a; char *s; if (!a) { out(n, S(field(0)), S(ORS->v)); break; } if (!a->next) { out(n, S(ev(a)), S(ORS->v)); break; } if (!n->b) { for (; a; a = a->next) { ps(S(ev(a))); ps(a->next ? S(OFS->v) : S(ORS->v)); } break; } for (; a; a = a->next) { s = S(ev(a)); out(n, s, a->next ? S(OFS->v) : S(ORS->v)); } break; }
		case Y_PRINTF: if (n->a) out(n, lend(format(n->a)), ""); break;
		case Y_DEL: if (n->a->op == X_VAR) clear(array(n->a)); else { struct arr *a = array(n->a->a); char *k = key(n->a->b); u32 h = 0; const char *p; struct cell *c, **q; for (p = k; *p; p++) h = h * 31 + *p; for (q = &a->b[h & 63]; (c = *q); q = &c->next) if (!strcmp(c->key, k)) { *q = c->next; put(c->v.s); put((char *)c); break; } } break;
		case Y_EXIT: if (n->a) code_ = (int)N(ev(n->a)); jump_ = Y_EXIT; break; case Y_RET: { struct v v = n->a ? ev(n->a) : retv; if (v.t & 2) v.s = keep(v.s, strlen(v.s)); retv = v; jump_ = Y_RET; break; }
		default: jump_ = n->op;
		}
		drop(m);
	}
}
int awk_main(int c, char **v)
{
	struct rule *r; int i = 1; const char *src = NULL; char *s; rq = &rules;
#ifdef ONPC
	{ int fd = sys(NR_open, "/lib/libc.bin", 0, 0); sys(NR_mmap2, 0x10148000, 0x10000, 5, 0x12, fd, 0); }
#endif
	globals = zero(sizeof *globals); infd = -1; rec = keep("", 0); ib = (u8 *)get(1024);
	NF = cell(globals, "NF", 1); NR = cell(globals, "NR", 1); FNR = cell(globals, "FNR", 1); FS = cell(globals, "FS", 1); OFS = cell(globals, "OFS", 1); ORS = cell(globals, "ORS", 1); RS = cell(globals, "RS", 1); SUBSEP = cell(globals, "SUBSEP", 1); FILENAME = cell(globals, "FILENAME", 1); RSTART = cell(globals, "RSTART", 1); RLENGTH = cell(globals, "RLENGTH", 1);
	assign(FS, str_((char *)" ")); assign(OFS, str_((char *)" ")); assign(ORS, str_((char *)"\n")); assign(RS, str_((char *)"\n")); assign(SUBSEP, str_((char *)"\034")); assign(NR, num_(0)); assign(NF, num_(0)); { struct cell *e = cell(globals, "ENVIRON", 1); e->a = zero(sizeof(struct arr)); for (int k = 0; environ[k]; k++) { char *q = strchr(environ[k], '='); if (q) assign(cell(e->a, lend(keep(environ[k], q - environ[k])), 1), outside(q + 1)); } }
	for (; i < c && v[i][0] == '-' && v[i][1]; i++) { char o = v[i][1], *w; if (!strcmp(v[i], "--")) { i++; break; } if (!strchr("Fvf", o)) return usage() + 1; w = v[i][2] ? v[i] + 2 : ++i < c ? v[i] : NULL; if (!w) return usage() + 1; if (o == 'F') { int x; if (*w == '\\') { escape(w + 1, &x); w = keep("", 1); w[0] = x; w[1] = 0; } else if (!strcmp(w, "t")) w = (char *)"\t"; assign(FS, str_(w)); } else if (o == 'v') { char *e = strchr(w, '='); if (!e) return usage() + 1; *e = 0; { char b[200]; u32 n = 0; const char *q = e + 1; while (*q && n < 199) { int x = *q++; if (x == '\\') q = escape(q, &x); b[n++] = x; } b[n] = 0; assign(cell(globals, w, 1), outside(b)); } } else { int fd = sys(NR_open, w, 0, 0); u32 n; if (fd < 0) return fail(w, fd) + 1; if (!(src = readall(fd, &n, NULL))) return fail(w, 12) + 1; } }
	if (!src) { if (i >= c) return usage() + 1; src = v[i++]; } P = src; program(); args = v + i; nargs = c - i; argi = 0;
	for (r = rules; r && !jump_; r = r->next) if (r->kind == K_BEGIN) run_(r->body);
	for (r = rules; r && r->kind == K_BEGIN; r = r->next) ;
	if (r && !jump_) while (!jump_ && (s = nextline())) { record(s); for (r = rules; r && !jump_; r = r->next) { struct tmp *m = tmps; if (r->kind) continue; if (r->pat2) { if (!r->on) { if (!T(ev(r->pat))) { drop(m); continue; } r->on = 1; } if (T(ev(r->pat2))) r->on = 0; } else if (r->pat && !T(ev(r->pat))) { drop(m); continue; } drop(m); if (r->body) run_(r->body); else ps(S(field(0))), ps(S(ORS->v)), drop(m); } if (jump_ == Y_NEXT) jump_ = 0; }
	if (jump_ == Y_EXIT && 0) return code_; { int ex = jump_ == Y_EXIT; jump_ = 0; (void)ex; for (r = rules; r && !jump_; r = r->next) if (r->kind == K_END) run_(r->body); }
	flush(); return code_;
}
