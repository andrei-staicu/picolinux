/* commands for text; a pipe's worth of the usual Unix tools */
#include "pico.h"
#define LB scratch			/* a line */
#define LBLEN 1024
#define RB (scratch + 1408)		/* read buffer */
#define RBLEN 440			/* the end of scratch is for patterns */
static int rfd; static u32 rp, rn;
static int gc(void) { if (rp == rn) { long r = sys(NR_read, rfd, RB, RBLEN); if (r <= 0) return -1; rn = r; rp = 0; } return (u8)RB[rp++]; }
/* The next input: a named file, "-" or, without names, standard input once. 0 at the end, -1 after an error message. */
static int input(int c, char **v, int *i)
{
	rp = rn = 0; if (rfd > 0) sys(NR_close, rfd);
	rfd = 0;
	if (!c) return (*i)++ == 0;
	if (*i >= c) return 0;
	{ const char *f = v[(*i)++]; struct stat64 st; if (f[0] == '-' && !f[1]) return 1; if ((rfd = sys(NR_open, f, 0, 0)) < 0) { int e = rfd; rfd = 0; fail(f, e); return -1; } if (sys(197, rfd, &st) >= 0 && ISDIR(st.mode)) { fail(f, 21); return -1; } }
	return 1;
}
static long getln(void)		/* a line without its end; longer ones are cut; -1 at the end */
{ u32 n = 0; int c = gc(); if (c < 0) return -1; for (; c >= 0 && c != '\n'; c = gc()) if (n < LBLEN - 1) LB[n++] = c; LB[n] = 0; return n; }
static int lower(int c) { return c >= 'A' && c <= 'Z' ? c | 32 : c; }

/* ---- patterns: a small program that is run with backtracking. Bytes stand for themselves, except these: ---- */
enum { R_ANY = 1, R_BOL, R_EOL, R_SET, R_SETEND, R_STAR, R_PLUS, R_OPT, R_REP = 14, R_NOT, R_RANGE, R_OPEN, R_CLOSE, R_SPLIT, R_SPLITB, R_JMP, R_WORD, R_WBEG, R_WEND, R_REF };
/* R_REP min+1 max+1; R_OPEN/R_CLOSE/R_REF group+1; R_SPLIT/R_SPLITB/R_JMP distance+128: go on, but if that
 * fails jump (SPLIT) or jump first (SPLITB) */
#define CAP ((const char **)(scratch + 1848))	/* where groups 1..9 begin and end */
static u8 ic_, ext_, groups_; static const char *rs; static char *ro, *rend;
static void out1(int c) { if (ro < rend) *ro = c; ro++; }
static int span(const char *from, const char *to) { int d = to - from; if (d < -120 || d > 120) ro = rend + 1; return d + 128; }
static void room(char *at, int n) { if (ro + n <= rend) memmove(at + n, at, ro - at); ro += n; }
static void alternatives(int depth);
static int repeat(int *lo, int *hi)	/* is there a * + ? or {..} next? */
{
	const char *p = rs; int esc = !ext_ && *p == '\\';
	if (*p == '*') { rs++; *lo = 0; *hi = 254; return R_STAR; }
	p += esc; if (!ext_ && !esc) return 0;
	if (*p == '+') { rs = p + 1; *lo = 1; *hi = 254; return R_PLUS; }
	if (*p == '?') { rs = p + 1; *lo = 0; *hi = 1; return R_OPT; }
	if (*p != '{' || p[1] < '0' || p[1] > '9') return 0;
	*lo = *hi = num(p + 1, &p); if (*p == ',') *hi = p[1] >= '0' && p[1] <= '9' ? (int)num(p + 1, &p) : (p++, 254);
	if (!ext_ && *p == '\\') p++;
	if (*p != '}' || *lo > *hi || *hi > 254) { ro = rend + 1; return 0; }
	rs = p + 1; return R_REP;
}
static void set(void)			/* [..], rs behind the [ */
{
	static const char cl[] = "alpha a\220zA\220Z\0digit 0\2209\0alnum a\220zA\220Z0\2209\0space \t\n\r \0upper A\220Z\0lower a\220z\0punct !\220/:\220@{\220~\0"; const char *k;
	out1(R_SET); if (*rs == '^') out1(R_NOT), rs++;
	do {
		if (!*rs) { ro = rend + 1; return; }
		if (*rs == '[' && rs[1] == ':') {
			for (k = cl; *k && strncmp(k, rs + 2, 5); k += strlen(k) + 1) ;
			if (!*k) { ro = rend + 1; return; }
			for (k += 6; *k; k++) out1(*k == '\220' ? R_RANGE : *k);
			rs += 9; continue;
		}
		if (rs[1] == '-' && rs[2] && rs[2] != ']') { out1(*rs); out1(R_RANGE); out1(rs[2]); rs += 3; } else out1(*rs++);
	} while (*rs != ']');
	rs++; out1(R_SETEND);
}
static int atom(int depth)		/* 1: may be repeated, 2: a group, 0: not */
{
	int c = *rs++;
	if (c == '.') { out1(R_ANY); return 1; }
	if (c == '[') { set(); return 1; }
	if (c == '\\' && *rs) {
		c = *rs++;
		if (!ext_ && c == '(') goto group;
		if (c == 't') { out1('\t'); return 1; }
		if (c == 'n') { out1('\n'); return 1; }
		if (strchr("sdwSDW", c)) { const char *k = lower(c) == 's' ? "\t\r " : lower(c) == 'd' ? "0\2209" : "a\220zA\220Z0\2209_"; out1(R_SET); if (c < 'a') out1(R_NOT); for (; *k; k++) out1(*k == '\220' ? R_RANGE : *k); out1(R_SETEND); return 1; }
		if (c == 'b' || c == '<' || c == '>') { out1(c == 'b' ? R_WORD : c == '<' ? R_WBEG : R_WEND); return 0; }
		if (c >= '1' && c <= '9') { out1(R_REF); out1(c - '0' + 1); return 0; }
	} else if (ext_ && c == '(') {
group:		if (groups_ < 9) groups_++;
		c = groups_; out1(R_OPEN); out1(c + 1); alternatives(depth + 1); if (!ext_ && *rs == '\\') rs++;
		if (*rs != ')') ro = rend + 1; else rs++;
		out1(R_CLOSE); out1(c + 1); return 2;
	}
	out1(ic_ ? lower(c) : c); return 1;
}
static void alternatives(int depth)
{
	char *start = ro, *b, *g; int k, lo, hi, n; const char *first = rs;
	if (depth > 6) { ro = rend + 1; return; }
	while (*rs && ro <= rend) {
		if (ext_ ? *rs == ')' && depth : *rs == '\\' && rs[1] == ')') return;
		if (ext_ ? *rs == '|' : *rs == '\\' && rs[1] == '|') {	/* SPLIT first JMP rest */
			rs += 2 - ext_; room(start, 2); if (ro > rend) return;
			start[0] = R_SPLIT; start[1] = span(start, ro + 2); g = ro; out1(R_JMP); out1(0); alternatives(depth); if (ro <= rend) g[1] = span(g, ro);
			return;
		}
		if (*rs == '^' && (rs == first || ext_)) { rs++; out1(R_BOL); continue; }
		if (*rs == '$' && (!rs[1] || (ext_ ? rs[1] == '|' || rs[1] == ')' : rs[1] == '\\' && (rs[2] == '|' || rs[2] == ')')))) { rs++; out1(R_EOL); continue; }
		if (*rs == '*' && rs == first) { rs++; out1('*'); continue; }
		b = ro; k = atom(depth); if (!k || !(n = repeat(&lo, &hi))) continue;
		if (k == 1) { out1(n); if (n == R_REP) out1(lo + 1), out1(hi + 1); continue; }
		n = ro - b;	/* a group: copies of it with jumps */
		if (ro + 2 > rend) return;
		if (hi == 254 && lo <= 1) { if (!lo) { room(b, 2); b[0] = R_SPLIT; b[1] = span(b, ro + 2); g = b + 2; } else g = b; k = span(ro, g); out1(R_SPLITB); out1(k); continue; }
		for (k = 1; k < lo; k++) { if (ro + n > rend) { ro = rend + 1; return; } memcpy(ro, b, n); ro += n; }
		if (hi == 254) { k = span(ro, ro - n); out1(R_SPLITB); out1(k); continue; }
		if (!lo) { room(b, 2); if (ro > rend) return; b[0] = R_SPLIT; b[1] = span(b, ro); b += 2; k = 1; } else k = lo;
		for (; k < hi; k++) { if (ro + n + 2 > rend) { ro = rend + 1; return; } g = ro; out1(R_SPLIT); out1(span(g, g + n + 2)); memcpy(ro, b, n); ro += n; }
	}
}
int compile(const char *s, char *o, u32 max, int ext, int fixed)
{
	ro = o; rend = o + max - 2; ext_ = ext; rs = s; groups_ = 0;
	if (fixed) for (; *s; s++) out1(ic_ ? lower(*s) : *s); else { alternatives(0); if (*rs) return -1; }
	if (ro > rend) return -1;
	*ro = 0; return 0;
}
static int isword(int c) { return (c | 32) >= 'a' && (c | 32) <= 'z' ? 1 : (c >= '0' && c <= '9') || c == '_'; }
static const char *after(const char *p) { if (*p == R_SET) { for (p++; *p != R_SETEND; p++) ; } return p + 1; }
static int one(const char *p, int c)
{
	int l = ic_ ? lower(c) : c, not = 0, hit = 0;
	if (*p == R_ANY) return 1;
	if (*p != R_SET) return (u8)*p == l;
	if (*++p == R_NOT) not = 1, p++;
	for (; *p != R_SETEND; p++) {
		if (p[1] == R_RANGE) { u8 a = p[0], b = p[2]; if ((c >= a && c <= b) || (ic_ && ((l >= a && l <= b) || ((l & ~32) >= a && (l & ~32) <= b)))) hit = 1; p += 2; }
		else if ((u8)*p == c || (ic_ && lower(*p) == l)) hit = 1;
	}
	return hit ^ not;
}
static u8 deep_;
static const char *here(const char *p, const char *s, const char *bol)	/* where the match ends, or NULL */
{
	for (;;) {
		const char *n, *r;
		switch (*p) {
		case 0: return s;
		case R_BOL: if (s != bol) return NULL; p++; continue;
		case R_EOL: if (*s) return NULL; p++; continue;
		case R_WORD: case R_WBEG: case R_WEND: { int a = s > bol && isword((u8)s[-1]), b = isword((u8)*s); if (a == b || (*p == R_WBEG && a) || (*p == R_WEND && b)) return NULL; p++; continue; }
		case R_OPEN: CAP[2 * ((u8)p[1] - 2)] = s; p += 2; continue;
		case R_CLOSE: CAP[2 * ((u8)p[1] - 2) + 1] = s; p += 2; continue;
		case R_JMP: p += (u8)p[1] - 128; continue;
		case R_REF: { const char *a = CAP[2 * ((u8)p[1] - 2)], *b = CAP[2 * ((u8)p[1] - 2) + 1]; for (; a && a < b; a++) if (*a != *s++) return NULL; p += 2; continue; }
		case R_SPLIT: case R_SPLITB:
			if (deep_ > 40) return NULL;
			deep_++; r = here(*p == R_SPLIT ? p + 2 : p + (u8)p[1] - 128, s, bol); deep_--; if (r) return r;
			p = *p == R_SPLIT ? p + (u8)p[1] - 128 : p + 2; continue;
		}
		n = after(p);
		if (*n == R_STAR || *n == R_PLUS || *n == R_OPT || *n == R_REP) {
			int k = 0, min = *n == R_PLUS, max = *n == R_OPT ? 1 : 1 << 30;
			if (*n == R_REP) min = (u8)n[1] - 1, max = (u8)n[2] == 255 ? 1 << 30 : (u8)n[2] - 1, n += 2;
			while (k < max && s[k] && one(p, (u8)s[k])) k++;
			if (!n[1]) return k >= min ? s + k : NULL;
			for (; k >= min; k--) if ((r = here(n + 1, s + k, bol))) return r;
			return NULL;
		}
		if (!*s || !one(p, (u8)*s)) return NULL;
		s++; p = n;
	}
}
const char *search(const char *re, const char *s, const char *bol, const char **end)	/* the first match */
{
	for (;; s++) {
		memset(CAP, 0, 72); if ((*end = here(re, s, bol))) return s;
		if (!*s) return NULL;
	}
}
/* ---- grep ---- */
enum { G_i = 1, G_v = 2, G_n = 4, G_c = 8, G_l = 16, G_q = 32, G_E = 64, G_F = 128, G_w = 256, G_o = 512, G_h = 1024, G_H = 2048, G_r = 4096, G_R = 8192, G_s = 16384, G_e = 32768, G_A = 65536, G_x = 1 << 17 };
int matches(const char *re, const char *s) { char b[300]; const char *e; ic_ = 0; return compile(re, b, sizeof b, 1, 0) ? 2 : !search(b, s, s, &e); }	/* for [[ X =~ RE ]] */
#define RE (scratch + 1024)
static u32 gf, gafter; static int ghit, gname, gcolor;
static const char *found(const char *s, const char **e)
{
	const char *m = s;
	while ((m = search(RE, m, LB, e))) {
		if ((!(gf & G_w) || ((m == LB || !isword(m[-1])) && !isword(**e))) && (!(gf & G_x) || (m == LB && !**e))) return m;
		if (!*m) return NULL;
		m++;
	}
	return NULL;
}
static void where(const char *name, u32 line, int sep) { if (gname) pf(gcolor ? "\033[35m%s\033[36m%c\033[0m" : "%s%c", name, sep); if (gf & G_n) pf(gcolor ? "\033[32m%u\033[36m%c\033[0m" : "%u%c", line, sep); }
static void grep_input(const char *name)
{
	u32 line = 0, n = 0, left = 0; const char *m, *e, *s; long l;
	while ((l = getln()) >= 0) {
		line++; m = found(LB, &e);
		if (!m == !(gf & G_v)) { if (left) { left--; where(name, line, '-'); pf("%s\n", LB); } continue; }
		n++; ghit = 1; if (gf & G_q) return;
		if (gf & G_l) { pf("%s\n", name); return; }
		if (gf & G_c) continue;
		left = gafter;
		if (gf & G_o) { for (; m; m = found(s, &e)) { s = e > m ? e : m + 1; if (e > m) { where(name, line, ':'); for (; m < e; m++) pc(*m); pc('\n'); } if (s > LB + l) break; } continue; }
		where(name, line, ':');
		if (gcolor && m) { for (s = LB; m && e > m; m = *s ? found(s, &e) : NULL) { while (s < m) pc(*s++); ps("\033[1;31m"); while (s < e) pc(*s++); ps("\033[0m"); } ps(s); pc('\n'); }
		else pf("%s\n", LB);
	}
	if (gf & G_c) { if (gname) pf("%s:", name); pf("%u\n", n); }
}
static int grep_tree(char *path, int depth)
{
	struct stat64 st; char name[NAMELEN] = ""; u32 n = strlen(path); int fd, ret = 0;
	if (sys(depth ? NR_lstat64 : NR_stat64, path, &st) < 0) return fail(path, 2);
	if (ISREG(st.mode)) { if ((fd = sys(NR_open, path, 0, 0)) < 0) return fail(path, fd); rfd = fd; rp = rn = 0; grep_input(path); sys(NR_close, fd); rfd = 0; return 0; }
	if (!ISDIR(st.mode) || depth > 7) return 0;
	while (nextname(path, ALL, name, name) > 0) { u32 l = strlen(name); if (n + l > 126) continue; path[n] = '/'; memcpy(path + n + 1, name, l + 1); ret |= grep_tree(path, depth + 1); path[n] = 0; }
	return ret;
}
int grep_main(int c, char **v)
{
	const char *a[2] = { NULL, NULL }; int i = 0, r, err = 0;
	gf = opts(&c, &v, "ivnclqEFwohHrRse:A:x", a); if (me[0] == 'e') gf |= G_E; if (me[0] == 'f') gf |= G_F;
	if (!a[0]) { if (!c) return usage() + 1; a[0] = *v++; c--; }
	if (a[1]) gafter = num(a[1], NULL);
	ic_ = !!(gf & G_i); if (compile(a[0], RE, 380, !!(gf & G_E), !!(gf & G_F))) return bad("cannot use this pattern") + 1;
	gcolor = term(1, NULL); gname = gf & G_H || (c > 1 && !(gf & G_h)) || (gf & (G_r | G_R) && !(gf & G_h));
	if (gf & (G_r | G_R)) {
		char path[128]; char *dot[] = { ".", NULL }; if (!c) v = dot, c = 1;
		for (; i < c; i++) { u32 l = strlen(v[i]); if (l > 120) continue; memcpy(path, v[i], l + 1); while (l > 1 && path[l - 1] == '/') path[--l] = 0; err |= grep_tree(path, 0); }
	}
	else while ((r = input(c, v, &i))) { if (r < 0) err = 1; else grep_input(c ? v[i - 1] : "(standard input)"); if (ghit && gf & G_q) return 0; }
	return err && !(gf & G_q && ghit) ? 2 : !ghit;
}
/* ---- sed: s y d p q = a i c n; addresses N, $, /re/, a,b, with ! ---- */
struct scmd { short from, to; int a, b; short re, with; u8 op, g, p, on, not, nth, ic; };	/* offsets into the text of patterns */
static char *T_;
static const char *until(const char *p, int d, char *b, u32 max)	/* text up to the delimiter, which loses its backslash */
{
	u32 q = 0; int in = 0;
	for (; *p && (*p != d || in); p++) {
		if (*p == '\\' && p[1] == d) p++; else if (*p == '\\' && p[1] && q < max - 2) b[q++] = *p++; else if (*p == '[' && !in) in = 1; else if (*p == ']' && in > 1) in = 0;
		if (in) in++;
		if (in == 3 && *p == ']') in = 2;	/* [] and [^] begin with it */
		if (q < max - 1) b[q++] = *p;
	}
	b[q] = 0; return *p ? p + 1 : NULL;
}
static int sed_parse(struct scmd *cmd, int k, const char *p, char **t, char *end, int ext)	/* the number of commands, or -1 */
{
	char b[160], *o; int w;
	while (*p) {
		struct scmd *m = &cmd[k];
		while (*p == ' ' || *p == ';' || *p == '\n' || *p == '}') p++;
		if (!*p) break;
		if (k == 8) return bad("at most 8 commands"), -1;
		memset(m, 0, sizeof *m); m->from = m->to = -1; m->a = m->b = -1;
		for (w = 0; w < 2; w++) {	/* addresses: a number, $ (0) or a pattern */
			int *ln = w ? &m->b : &m->a; short *re = w ? &m->to : &m->from;
			if (*p >= '0' && *p <= '9') *ln = num(p, &p); else if (*p == '$') *ln = 0, p++;
			else if (*p == '/') { ic_ = 0; if (!(p = until(p + 1, '/', b, sizeof b)) || compile(b, *t, end - *t, ext, 0)) goto wrong; *re = *t - T_; *t += strlen(*t) + 1; }
			if (w || *p != ',') break;
			p++;
		}
		while (*p == ' ') p++;
		if (*p == '!') m->not = 1, p++;
		m->op = *p++; m->with = *t - T_; o = *t;
		if (m->op == 's' || m->op == 'y') {
			char d = *p++; const char *f;
			if (!d || !(p = until(p, d, b, sizeof b))) goto wrong;
			for (f = p; *f && *f != d; f++) if (*f == '\\' && f[1]) f++;
			if (!*f) goto wrong;
			for (f++; (*f | 32) == 'i' || *f == 'g' || *f == 'p' || (*f >= '0' && *f <= '9'); f++) if ((*f | 32) == 'i') m->ic = 1; else if (*f == 'g') m->g = 1; else if (*f == 'p') m->p = 1; else m->nth = m->nth * 10 + *f - '0';
			ic_ = m->ic;
			if (m->op == 's') { if (compile(b, o, end - o, ext, 0)) goto wrong; m->re = o - T_; o += strlen(o) + 1; }
			else { m->re = o - T_; for (w = 0; b[w] && o < end - 1; w++) *o++ = b[w]; *o++ = 0; }
			m->with = o - T_;
			for (; *p != d; p++) {	/* \1 is the first match (&), \21 to \31 are the groups */
				if (o > end - 3) goto wrong;
				if (*p == '\\' && p[1]) { p++; *o++ = m->op == 's' && *p >= '1' && *p <= '9' ? *p - '0' + 16 : *p == 'n' ? '\n' : *p == 't' ? '\t' : *p; } else *o++ = *p == '&' && m->op == 's' ? 1 : *p;
			}
			*o++ = 0; p = f;
		}
		else if (m->op == 'a' || m->op == 'i' || m->op == 'c') { while (*p == ' ' || *p == '\\' || *p == '\n') p++; for (; *p && *p != '\n'; p++) { if (o > end - 3) goto wrong; *o++ = *p; } *o++ = 0; }
		else if (!m->op || !strchr("dpq=n", m->op)) return bad("only s y d p q n = a i c are here"), -1;
		*t = o; k++;
	}
	return k;
wrong:	return bad("cannot use this script"), -1;
}
static u32 substitute(struct scmd *m, char *o, u32 max)	/* the new line in o; its length + 1, or 0 when nothing fits */
{
	const char *s = LB, *f, *w, *e, *before = NULL; u32 n = 0, did = 0, k = 0;
	ic_ = m->ic;
	while ((f = search(T_ + m->re, s, LB, &e))) {
		int take;
		while (s < f && n < max) o[n++] = *s++;
		if (e == f && f == before) { if (!*s) break; if (n < max) o[n++] = *s; s++; continue; }	/* nothing, right behind the last match */
		take = ++k >= (m->nth ? m->nth : 1u); before = e;
		if (take) for (did = 1, w = T_ + m->with; *w; w++) {
			const char *a = NULL, *z = NULL; if (*w == 1) a = f, z = e; else if (*w > 16 && *w < 26) a = CAP[2 * (*w - 17)], z = CAP[2 * (*w - 17) + 1]; else { if (n < max) o[n++] = *w; continue; }
			while (a && a < z && n < max) o[n++] = *a++;
		} else while (s < e && n < max) o[n++] = *s++;
		s = e; if (take && !m->g) break;
		if (e == f) { if (!*s) break; if (n < max) o[n++] = *s; s++; }
	}
	if (!did) return 0;
	while (*s && n < max) o[n++] = *s++;
	o[n] = 0; return n + 1;
}
int sed_main(int c, char **v)
{
	struct scmd cmd[8]; char *const T = scratch + 1024, *t = T, *const end = T + 380; int k = 0, i = 0, r, quiet = 0, inplace = 0, ext = 0, quit = 0; u32 line; long l; char **s = v + 1; const char *script[4]; int ns = 0; char tmp[80]; int out = 0;
	T_ = T;
	for (; *s && s[0][0] == '-' && s[0][1]; s++) {
		if (!strcmp(*s, "-n")) quiet = 1; else if (!strcmp(*s, "-i")) inplace = 1; else if (!strcmp(*s, "-E") || !strcmp(*s, "-r")) ext = 1; else if (!strcmp(*s, "-ne")) quiet = 1, script[ns++] = s[1] ? *++s : "";
		else if (!strcmp(*s, "-e") && s[1] && ns < 4) script[ns++] = *++s; else { fail(*s, 22); return usage(); }
	}
	if (!ns) { if (!*s) return usage(); script[ns++] = *s++; }
	c -= s - v; v = s;
	for (r = 0; r < ns; r++) if ((k = sed_parse(cmd, k, script[r], &t, end, ext)) < 0) return 1;
	if (inplace && !c) return usage();
	for (line = 0; (r = input(c, v, &i)); ) {
		if (r < 0) continue;
		if (inplace) { if (strlen(v[i - 1]) > 74) continue; memcpy(tmp, v[i - 1], strlen(v[i - 1]) + 1); memcpy(tmp + strlen(tmp), ".new", 5); flush(); if ((out = sys(NR_open, tmp, 01101, 0644)) < 0) return fail(tmp, out); ofd = out; line = 0; quit = 0; }
		for (; !quit && (l = getln()) >= 0; ) {
			int gone = 0, x, last; const char *e, *add_ = NULL;
			line++;
			last = rp == rn; if (last) { int ch = gc(); if (ch >= 0) rp--, last = 0; }	/* is there more? */
			if (last && !inplace && i < c) last = 0;
			for (x = 0; x < k && !gone; x++) {
				struct scmd *m = &cmd[x]; int hit, two = m->b >= 0 || m->to >= 0; ic_ = 0;
				hit = m->from >= 0 ? !!search(T + m->from, LB, LB, &e) : m->a > 0 ? (u32)m->a == line : m->a == 0 ? last : 1;
				if (two) { if (m->on) { hit = 1; if (m->to >= 0 ? !!search(T + m->to, LB, LB, &e) : m->b == 0 ? last : line >= (u32)m->b) m->on = 0; if (m->b > 0 && line > (u32)m->b) hit = 0; } else if (hit && !(m->b > 0 && line >= (u32)m->b)) m->on = 1; }
				if (hit == m->not) continue;
				if (m->op == 'd') gone = 1;
				else if (m->op == 'p') pf("%s\n", LB);
				else if (m->op == '=') pf("%u\n", line);
				else if (m->op == 'q') quit = 1, x = k;
				else if (m->op == 'n') { if (!quiet) pf("%s\n", LB); if (getln() < 0) gone = 1; else line++; }
				else if (m->op == 'i') pf("%s\n", T + m->with);
				else if (m->op == 'a') add_ = T + m->with;
				else if (m->op == 'c') { if (!two || !m->on) pf("%s\n", T + m->with); gone = 1; }
				else if (m->op == 'y') { char *q; for (q = LB; *q; q++) { const char *z = strchr(T + m->re, *q); if (z) *q = T[m->with + (z - (T + m->re))]; } }
				else { char o[LBLEN / 2]; u32 n = substitute(m, o, sizeof o - 1); if (n) { memcpy(LB, o, n); if (m->p) pf("%s\n", LB); } }
			}
			if (!gone && !quiet) pf("%s\n", LB);
			if (add_) pf("%s\n", add_);
		}
		if (inplace) { flush(); sys(NR_close, out); ofd = 1; { struct stat64 st; if (sys(NR_stat64, v[i - 1], &st) >= 0) sys(NR_chmod, tmp, st.mode & 0777); } if ((r = sys(NR_rename, tmp, v[i - 1])) < 0) fail(v[i - 1], r); }
		if (quit && !inplace) break;
	}
	return 0;
}
/* ---- cat, head, tail, wc, tee ---- */
int cat_main(int c, char **v)
{
	int i = 0, r, ret = 0; u32 f = opts(&c, &v, "nbAsEu", NULL), line = 0, blank = 0; long k, w, d;
	while ((r = input(c, v, &i))) {
		if (r < 0) { ret = 1; continue; }
		if (f & 31) {
			int ch, bol = 1;
			while ((ch = gc()) >= 0) {
				if (f & 8 && bol && ch == '\n') { if (blank++) continue; } else if (bol) blank = 0;
				if (bol && (f & 1 || (f & 2 && ch != '\n'))) pf("%6u\t", ++line);
				if (f & (4 | 16) && ch == '\n') pc('$');
				if (f & 4 && ch == '\t') { ps("^I"); bol = 0; continue; } if (f & 4 && ch < 32 && ch != '\n') { pf("^%c", ch + 64); bol = 0; continue; }
				pc(ch); bol = ch == '\n';
			}
			continue;
		}
		if (isfile(1)) {	/* what comes slowly is written as it comes */
			struct { int fd; short ev, re; } w1 = { rfd, 1, 0 }; int held = 0;
			for (;;) { if (held && sys(NR_poll, &w1, 1, 100) == 0) { if ((w = tofile(1, NULL, 0))) return fail("standard output", w); held = 0; } if ((k = sys(NR_read, rfd, scratch, 1024)) <= 0) break; if ((w = tofile(1, scratch, k))) return fail("standard output", w); held = 1; }
			if ((w = tofile(1, NULL, 0))) return fail("standard output", w);
		} else while ((k = sys(NR_read, rfd, scratch, 1024)) > 0) for (d = 0; d < k; d += w) if ((w = sys(NR_write, 1, scratch + d, k - d)) < 0) return fail("standard output", w);
		if (k < 0) ret = fail(c ? v[i - 1] : "standard input", k);
	}
	return ret;
}
/* head and tail: -N, -nN, -n N, -cN, -c N; tail also -n +N and -f */
static u32 count(int *c, char ***v, int *bytes, int *plus, int *follow)
{
	u32 n = 10; char **a = *v + 1;
	for (; *a && a[0][0] == '-' && a[0][1]; a++) {
		const char *p = a[0] + 1; if (!strncmp(p, "-lines=", 7) || !strncmp(p, "-bytes=", 7)) { *bytes = p[1] == 'b'; p += 7; }
		for (; *p; p++) {
			if ((*p == 'f' || *p == 'F') && follow) { *follow = 1; continue; }
			if (*p == 'q') continue;
			if (*p == 'n' || *p == 'c') { *bytes = *p == 'c'; if (!*++p) { if (!a[1]) break; p = *++a; } }
			if (*p == '+' && plus) *plus = 1, p++;
			if (*p < '0' || *p > '9') { fail(p, 22); usage(); sys(NR_exit, 1); }
			n = num(p, &p); if (*p == 'k' || *p == 'K') n *= 1024;
			break;
		}
	}
	*c -= a - *v; *v = a; return n;
}
int head_main(int c, char **v)
{
	int by = 0, i = 0, r, ret = 0, ch, k = 0; u32 n = count(&c, &v, &by, NULL, NULL), m;
	while ((r = input(c, v, &i))) {
		if (r < 0) { ret = 1; continue; }
		if (c > 1) pf("%s==> %s <==\n", k++ ? "\n" : "", v[i - 1]);
		for (m = n; m && (ch = gc()) >= 0; ) { pc(ch); if (by || ch == '\n') m--; }
	}
	return ret;
}
static u32 last_ones(const char *b, u32 len, u32 n, int by)	/* where the last n lines, or bytes, begin */
{ u32 k = len; if (by) return len > n ? len - n : 0; if (n) for (; k; k--) if (b[k - 1] == '\n' && k != len && !--n) break; return k; }
/* The end of what comes through a pipe: no more is kept than that takes. */
static char *ending(int fd, u32 *len, u32 *room, u32 want, int by)
{
	u32 size = 8192, n = 0; long r; char *m, *b = (char *)sys(NR_mmap2, 0, size, 3, 0x22, -1, 0); if (BADPTR(b)) return NULL;
	while ((r = sys(NR_read, fd, b + n, size - n)) > 0 || r == -4) if (r > 0 && (n += r) == size) {
		u32 k = last_ones(b, n, want, by); if (k >= size / 4) { memmove(b, b + k, n -= k); continue; }
		m = (char *)sys(NR_mmap2, 0, size * 2, 3, 0x22, -1, 0); if (BADPTR(m)) { sys(NR_munmap, b, size); return NULL; }
		memcpy(m, b + k, n -= k); sys(NR_munmap, b, size); b = m; size *= 2;
	}
	*len = n; *room = size; return b;
}
int tail_main(int c, char **v)
{
	int by = 0, plus = 0, follow = 0, i = 0, r, ret = 0, hdr = 0; u32 n = count(&c, &v, &by, &plus, &follow), len, room, k, m, at = 0; long w; struct stat64 st;
	while ((r = input(c, v, &i))) {
		char *b; int ch; if (r < 0) { ret = 1; continue; }
		if (c > 1) pf("%s==> %s <==\n", hdr++ ? "\n" : "", v[i - 1]), flush();
		if (plus) { for (m = n ? n - 1 : 0; m && (ch = gc()) >= 0; ) if (by || ch == '\n') m--; while ((ch = gc()) >= 0) pc(ch); flush(); at = (u32)sys(NR_lseek, rfd, 0, 1); continue; }
		if (sys(197, rfd, &st) >= 0 && ISREG(st.mode)) {	/* a file is read from its end, piece by piece */
			u32 size = (u32)st.size, off = size; if (by) off = size > n ? size - n : 0;
			else for (m = n; m && off; ) {
				u32 k2 = off > 1024 ? 1024 : off; sys(NR_lseek, rfd, off - k2, 0); if (sys(NR_read, rfd, scratch, k2) != (long)k2) break;
				for (k = k2; k; k--) if (scratch[k - 1] == '\n' && off - k2 + k != size && !--m) break;
				off -= k2 - k;
			}
			sys(NR_lseek, rfd, off, 0); while ((w = sys(NR_read, rfd, scratch, 1024)) > 0) sys(NR_write, 1, scratch, w); at = (u32)sys(NR_lseek, rfd, 0, 1); continue;
		}
		if (!(b = ending(rfd, &len, &room, n, by))) return fail(c ? v[i - 1] : "standard input", 12);
		for (k = last_ones(b, len, n, by); k < len && (w = sys(NR_write, 1, b + k, len - k)) > 0; k += w) ;
		sys(NR_munmap, b, room); at = (u32)sys(NR_lseek, rfd, 0, 1);
	}
	if (follow && c == 1 && !ret) {
		int fd = sys(NR_open, v[0], 0, 0); if (fd < 0) return 1;
		for (;; nap(500)) {
			if (sys(NR_stat64, v[0], &st) >= 0 && (u32)st.size < at) { ps("tail: the file was cut short\n"); flush(); at = 0; sys(NR_close, fd); if ((fd = sys(NR_open, v[0], 0, 0)) < 0) return 1; }
			sys(NR_lseek, fd, at, 0);
			while ((w = sys(NR_read, fd, scratch, 1024)) > 0) { at += w; sys(NR_write, 1, scratch, w); }
		}
	}
	return ret;
}
int wc_main(int c, char **v)
{
	u32 f = opts(&c, &v, "lwcm", NULL), t[3] = { 0 }, x[3]; int i = 0, r, ret = 0, ch, in, k, j;
	if (!f) f = 7;
	if (f & 8) f |= 4;
	for (;;) {
		r = input(c, v, &i); if (r < 0) { ret = 1; continue; }
		if (r) { memset(x, 0, sizeof x); in = 0; while ((ch = gc()) >= 0) { x[2]++; if (ch == '\n') x[0]++; if (ch <= ' ') in = 0; else if (!in) in = 1, x[1]++; } for (k = 0; k < 3; k++) t[k] += x[k]; }
		else { if (c < 2) break; memcpy(x, t, sizeof x); }
		for (k = j = 0; k < 3; k++) if (f >> k & 1) { if ((f & 7) == 1u << k) pf("%u", x[k]); else pf(j ? " %7u" : "%7u", x[k]); j++; }
		if (c) pf(" %s", r ? v[i - 1] : "total");
		pc('\n'); if (!r) break;
	}
	return ret;
}
int tee_main(int c, char **v)
{
	int fd[6], n = 0, i; u32 f = opts(&c, &v, "ai", NULL); long r; int ret = 0;
	for (i = 0; i < c && n < 6; i++) if ((fd[n] = sys(NR_open, v[i], 0101 | (f & 1 ? 02000 : 01000), 0644)) < 0) ret = fail(v[i], fd[n]); else n++;
	while ((r = sys(NR_read, 0, scratch, 1024)) > 0) { sys(NR_write, 1, scratch, r); for (i = 0; i < n; i++) if (sys(NR_write, fd[i], scratch, r) != r) ret = fail(v[i], 28); }
	return ret;
}
/* ---- sort, uniq, cut, tr ---- */
static u32 sf_, skey; static char ssep;
enum { S_n = 1, S_r = 2, S_u = 4, S_f = 8, S_k = 16, S_t = 32, S_h = 64, S_b = 128 };
static const char *keyof(const char *s)
{
	u32 k = skey; if (!k) return s;
	for (; --k; ) { if (ssep) { while (*s && *s != ssep) s++; if (*s) s++; } else { while (*s == ' ' || *s == '\t') s++; while (*s && *s != ' ' && *s != '\t') s++; } }
	if (!ssep) while (*s == ' ' || *s == '\t') s++;
	return s;
}
static int cmpnum(const char *a, const char *b)	/* signs, digits of any length, a fraction */
{
	int na, nb; u32 la, lb; int r;
	while (*a == ' ' || *a == '\t') a++;
	while (*b == ' ' || *b == '\t') b++;
	na = *a == '-'; nb = *b == '-'; a += na; b += nb;
	if (na != nb) { return na ? -1 : 1; }
	while (*a == '0') a++;
	while (*b == '0') b++;
	for (la = 0; a[la] >= '0' && a[la] <= '9'; la++) ;
	for (lb = 0; b[lb] >= '0' && b[lb] <= '9'; lb++) ;
	r = la != lb ? (la > lb ? 1 : -1) : strncmp(a, b, la);
	if (!r) { a += la; b += lb; if (*a == '.' || *b == '.') { const char *x = *a == '.' ? a + 1 : "", *y = *b == '.' ? b + 1 : ""; for (;; x++, y++) { int p = *x >= '0' && *x <= '9' ? *x : 0, q = *y >= '0' && *y <= '9' ? *y : 0; if ((p ? p : '0') != (q ? q : '0')) { r = (p ? p : '0') - (q ? q : '0'); break; } if (!p && !q) break; } } }
	return na ? -r : r;
}
static int cmpline(const char *a, const char *b)
{
	const char *x = keyof(a), *y = keyof(b); int r;
	if (sf_ & 256) { while (*x && *y) { if (*x >= '0' && *x <= '9' && *y >= '0' && *y <= '9') { u32 m = num(x, &x), n = num(y, &y); if (m != n) { r = m < n ? -1 : 1; goto end; } } else if (*x != *y) break; else x++, y++; } r = (u8)*x - (u8)*y; }	/* file2 before file10 */
	else if (sf_ & S_n) r = cmpnum(x, y);
	else if (sf_ & S_f) { while (*x && lower(*x) == lower(*y)) x++, y++; r = lower((u8)*x) - lower((u8)*y); }
	else r = strcmp(x, y);
	if (!r && !(sf_ & S_u)) r = strcmp(a, b);
end:	return sf_ & S_r ? -r : r;
}
int sort_main(int c, char **v)
{
	const char *a[2] = { NULL, NULL }; int i = 0, r, ret = 0; u32 len = 0, room = 0, n = 0, k, j, gap; char *b = NULL, **at;
	sf_ = opts(&c, &v, "nrufk:t:hbV", a); if (a[0]) skey = num(a[0], NULL); if (a[1]) ssep = a[1][0] == '\\' && a[1][1] == 't' ? '\t' : a[1][0];
	if (a[0]) for (const char *q = a[0]; *q; q++) if (*q == 'n') sf_ |= S_n; else if (*q == 'r') sf_ |= S_r;
	if (sf_ & S_h) sf_ |= S_n;
	while ((r = input(c, v, &i))) {
		u32 l, m; char *x; if (r < 0) { ret = 2; continue; }
		if (!(x = readall(rfd, &l, &m))) return fail("sort", 12);
		if (l && x[l - 1] != '\n') x[l++] = '\n';	/* readall leaves room for one more */
		if (!b) b = x, len = l, room = m;
		else { char *y = (char *)sys(NR_mmap2, 0, len + l + 1, 3, 0x22, -1, 0); if (BADPTR(y)) return fail("sort", 12); memcpy(y, b, len); memcpy(y + len, x, l); sys(NR_munmap, b, room); sys(NR_munmap, x, m); b = y; room = len + l + 1; len += l; }
	}
	if (!b) return ret;
	for (k = 0; k < len; k++) n += b[k] == '\n';
	at = (char **)sys(NR_mmap2, 0, 4 * n + 4, 3, 0x22, -1, 0); if (BADPTR(at)) return fail("sort", 12);
	for (k = j = n = 0; k < len; k++) if (b[k] == '\n') b[k] = 0, at[n++] = b + j, j = k + 1;
	for (gap = n / 2; gap; gap = gap == 2 ? 1 : gap * 5 / 11) for (k = gap; k < n; k++) { char *x = at[k]; for (j = k; j >= gap && cmpline(at[j - gap], x) > 0; j -= gap) at[j] = at[j - gap]; at[j] = x; }
	for (k = 0; k < n; k++) if (!(sf_ & S_u) || !k || cmpline(at[k - 1], at[k])) pf("%s\n", at[k]);
	return ret;
}
int uniq_main(int c, char **v)
{
	u32 f = opts(&c, &v, "cdui", NULL), n = 0; int i = 0, r; long l; char *last = (char *)sys(NR_mmap2, 0, LBLEN, 3, 0x22, -1, 0);
	if (BADPTR(last)) return fail("uniq", 12);
	if ((r = input(c > 1 ? 1 : c, v, &i)) < 0) return 1;
	for (;;) {
		int same = 0; l = getln();
		if (l >= 0 && n) { const char *a = last, *b = LB; while (*a && (f & 8 ? lower(*a) == lower(*b) : *a == *b)) a++, b++; same = !*a && !*b; }
		if (same) { n++; continue; }
		if (n && !(f & 2 && n < 2) && !(f & 4 && n > 1)) { if (f & 1) pf("%7u ", n); pf("%s\n", last); }
		if (l < 0) break;
		memcpy(last, LB, l + 1); n = 1;
	}
	return 0;
}
static int inlist(const char *s, u32 k)	/* 1,3-5,7- */
{
	while (*s) { u32 a = 1, b; if (*s != '-') a = num(s, &s); b = a; if (*s == '-') { s++; b = *s >= '0' && *s <= '9' ? num(s, &s) : ~0u; } if (k >= a && k <= b) return 1; if (*s != ',') break; s++; }
	return 0;
}
int cut_main(int c, char **v)
{
	const char *a[4] = { NULL, NULL, NULL, NULL }; u32 f = opts(&c, &v, "d:f:c:sb:", a), k; int i = 0, r, ret = 0; char d = a[0] ? a[0][0] : '\t'; const char *cs = a[2] ? a[2] : a[3];
	if (!a[1] == !cs) return usage();
	while ((r = input(c, v, &i))) {
		if (r < 0) { ret = 1; continue; }
		while (getln() >= 0) {
			char *p = LB, *q; int any = 0;
			if (cs) { for (k = 1; *p; p++, k++) if (inlist(cs, k)) pc(*p); pc('\n'); continue; }
			if (!strchr(LB, d)) { if (!(f & 8)) pf("%s\n", LB); continue; }
			for (k = 1; p; k++, p = q) { if ((q = strchr(p, d))) *q++ = 0; if (inlist(a[1], k)) { if (any++) pc(d); ps(p); } }
			pc('\n');
		}
	}
	return ret;
}
static u32 trset(const char *s, u8 *o)	/* a-z, \n, [:upper:] */
{
	u32 n = 0; int x, y;
	while (*s && n < 256) {
		if (!strncmp(s, "[:", 2)) { const char *t = s + 2; int lo = 0, hi = -1; if (!strncmp(t, "upper", 5)) lo = 'A', hi = 'Z'; else if (!strncmp(t, "lower", 5)) lo = 'a', hi = 'z'; else if (!strncmp(t, "digit", 5)) lo = '0', hi = '9'; else if (!strncmp(t, "space", 5)) { for (t = " \t\n\r\v\f"; *t; ) o[n++] = *t++; } else if (!strncmp(t, "al", 2)) { for (x = 'A'; x <= 'Z' && n < 200; x++) o[n++] = x; for (x = 'a'; x <= 'z' && n < 230; x++) o[n++] = x; if (t[2] == 'n') lo = '0', hi = '9'; } else if (!strncmp(t, "punct", 5)) { for (x = 33; x < 127 && n < 250; x++) if (!((x | 32) >= 'a' && (x | 32) <= 'z') && !(x >= '0' && x <= '9')) o[n++] = x; } for (; lo <= hi && n < 256; lo++) o[n++] = lo; s += 9; continue; }
		x = (u8)*s++; if (x == '\\' && *s) { x = *s++; x = x == 'n' ? '\n' : x == 't' ? '\t' : x == 'r' ? '\r' : x == '0' ? 0 : x; }
		y = x; if (*s == '-' && s[1]) y = (u8)s[1], s += 2;
		for (; x <= y && n < 256; x++) o[n++] = x;
	}
	return n;
}
int tr_main(int c, char **v)
{
	u32 f = opts(&c, &v, "dscC", NULL), n, m = 0, i; u8 *const a = (u8 *)scratch, *const b = a + 256, *const map = a + 512, *const in = a + 768; int ch, last = -1, comp = !!(f & 12);
	if (c < 1 || (!(f & 1) && !(f & 2) && c < 2)) return usage();
	n = trset(v[0], a); if (c > 1) m = trset(v[1], b);
	memset(in, comp, 256); for (i = 0; i < n; i++) in[a[i]] = !comp;
	for (i = 0; i < 256; i++) map[i] = i;
	if (m && !(f & 1)) { if (comp) { for (i = 0; i < 256; i++) if (in[i]) map[i] = b[m - 1]; } else for (i = 0; i < n; i++) map[a[i]] = b[i < m ? i : m - 1]; }
	if (f & 2 && c > 1) { memset(in + 256 - 256, 0, 0); }
	while ((ch = gc()) >= 0) {
		int hit = in[ch], o = map[ch];
		if (f & 1 && hit) continue;
		if (f & 2) { int sq; if (c > 1) { for (sq = i = 0; i < m; i++) if (b[i] == o) sq = 1; } else sq = hit; if (sq && o == last) continue; }
		last = o; pc(o);
	}
	return 0;
}
/* ---- small ones ---- */
const char *escape(const char *p, int *ch)	/* after a backslash */
{
	int v = 0, k; const char *q = "a\ab\be\033f\fn\nr\rt\tv\v\\\\"; 
	if (*p == 'x') { for (k = 0, p++; k < 2; k++, p++) { int d = lower(*p); if (d >= '0' && d <= '9') v = v * 16 + d - '0'; else if (d >= 'a' && d <= 'f') v = v * 16 + d - 'a' + 10; else break; } *ch = v; return p; }
	if (*p >= '0' && *p <= '7') { for (k = 0; k < 3 + (*p == '0') && *p >= '0' && *p <= '7'; k++) v = v * 8 + *p++ - '0'; *ch = v & 255; return p; }
	for (; *q; q += 2) if (*q == *p) { *ch = q[1]; return p + 1; }
	*ch = '\\'; return p;
}
int echo_main(int c, char **v)
{
	int i = 1, nl = 1, esc = 0, ch;
	for (; i < c && v[i][0] == '-' && v[i][1]; i++) { const char *p = v[i] + 1; while (*p == 'n' || *p == 'e' || *p == 'E') p++; if (*p) break; for (p = v[i] + 1; *p; p++) if (*p == 'n') nl = 0; else esc = *p == 'e'; }
	for (; i < c; i++) {
		if (!esc) ps(v[i]);
		else for (const char *p = v[i]; *p; ) if (*p == '\\' && p[1] == 'c') return 0; else if (*p == '\\' && p[1]) p = escape(p + 1, &ch), pc(ch); else pc(*p++);
		if (i + 1 < c) pc(' ');
	}
	if (nl) pc('\n');
	return 0;
}
int printf_main(int c, char **v)	/* %s %d %u %x %o %c %b %% with width and zeros; the format repeats */
{
	int i = 2, used, ch; if (c < 2) return usage();
	do {
		const char *p = v[1]; used = 0;
		while (*p) {
			if (*p == '\\' && p[1]) { p = escape(p + 1, &ch); pc(ch); continue; }
			if (*p != '%') { pc(*p++); continue; }
			if (p[1] == '%') { pc('%'); p += 2; continue; }
			{ char f[12] = "%"; int k = 1; const char *a = i < c ? v[i] : ""; for (p++; *p && k < 9 && strchr("-0123456789.", *p); p++) if (*p != '.') f[k++] = *p; else while (p[1] >= '0' && p[1] <= '9') p++; f[k] = *p; f[k + 1] = 0; if (i < c) i++; used = 1;
				if (*p == 's') pf(f, a); else if (*p == 'b') { while (*a) if (*a == '\\' && a[1]) a = escape(a + 1, &ch), pc(ch); else pc(*a++); } else if (*p == 'c') { if (*a) pc(*a); }
				else if (*p == 'd' || *p == 'i' || *p == 'u' || *p == 'x' || *p == 'o') { u32 n = *a == '\'' || *a == '"' ? (u8)a[1] : *a == '-' ? -num(a + 1, NULL) : num(a, NULL); if (*p == 'i') f[k] = 'd'; pf(f, n); }
				else return bad("unknown format"); 
				if (*p) p++; }
		}
	} while (used && i < c);
	return 0;
}
int seq_main(int c, char **v)
{
	int a = 1, b, s = 1, i; int n[3];
	if (c < 2 || c > 4) return usage();
	for (i = 1; i < c; i++) n[i - 1] = v[i][0] == '-' ? -(int)num(v[i] + 1, NULL) : (int)num(v[i], NULL);
	b = n[c - 2]; if (c > 2) a = n[0]; if (c > 3) s = n[1];
	if (!s) return usage();
	for (; s > 0 ? a <= b : a >= b; a += s) pf("%d\n", a);
	return 0;
}
int yes_main(int c, char **v) { for (;;) { ps(c > 1 ? v[1] : "y"); pc('\n'); } }
int hexdump_main(int c, char **v)
{
	int i = 0, r, k, n; u32 o = 0, f = opts(&c, &v, "Cn:", NULL); (void)f; u8 b[16];
	while ((r = input(c, v, &i))) {
		if (r < 0) return 1;
		do {
			for (n = 0; n < 16 && (k = gc()) >= 0; n++) b[n] = k;
			if (!n) break;
			pf("%08x ", o); o += n;
			for (k = 0; k < 16; k++) { if (k == 8) pc(' '); if (k < n) pf(" %02x", b[k]); else ps("   "); }
			ps("  |"); for (k = 0; k < n; k++) pc(b[k] >= 32 && b[k] < 127 ? b[k] : '.'); ps("|\n");
		} while (n == 16);
	}
	pf("%08x\n", o); return 0;
}
int cmp_main(int c, char **v)
{
	int a, b; long i, n, m; u32 at = 0, line = 1, f = opts(&c, &v, "s", NULL); if (c != 2) return usage() + 1;
	a = b = 0; if (strcmp(v[0], "-") && (a = sys(NR_open, v[0], 0, 0)) < 0) return fail(v[0], a) + 1;
	if (strcmp(v[1], "-") && (b = sys(NR_open, v[1], 0, 0)) < 0) return fail(v[1], b) + 1;
	for (;;) {
		n = sys(NR_read, a, scratch, 512); m = sys(NR_read, b, scratch + 512, 512);
		if (n < 0 || m < 0) return fail(n < 0 ? v[0] : v[1], n < 0 ? n : m) + 1;
		for (i = 0; i < n && i < m; i++, at++) { if (scratch[i] != scratch[512 + i]) { if (!(f & 1)) pf("%s %s differ: byte %u, line %u\n", v[0], v[1], at + 1, line); return 1; } line += scratch[i] == '\n'; }
		if (n != m) { if (!(f & 1)) pf("cmp: EOF on %s after byte %u\n", n < m ? v[0] : v[1], at); return 1; }
		if (!n) return 0;
	}
}
/* xargs [-n N] [-I {}] CMD..: words of the input as arguments */
int xargs_main(int c, char **v)
{
	const char *a[2] = { NULL, NULL }; u32 f = opts(&c, &v, "n:I:0rt", a), max = a[0] ? num(a[0], NULL) : 40, k, n = 0; char *w[52], *b, *e; int ch, ret = 0, i, ran = 0, zero = !!(f & 4); char *echo_[] = { "echo", NULL };
	if (!c) v = echo_, c = 1;
	if (c > 10) return usage();
	if (a[1]) max = 1;
	if (max > 40) max = 40;
	b = (char *)sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0); if (BADPTR(b)) return fail("xargs", 12);
	for (e = b, ch = 0; ch >= 0; ) {
		char *s = e; int q = 0;
		while ((ch = gc()) >= 0 && (zero ? ch != 0 : q || (a[1] ? ch != '\n' : ch > ' '))) { if (!zero && (ch == '"' || ch == '\'') && (!q || q == ch)) { q = q ? 0 : ch; continue; } if (e < b + 4094) *e++ = ch; }
		if (e > s) *e++ = 0, w[c + n++] = s;
		if (n == max || e > b + 3000 || (ch < 0 && (n || (!ran && !a[1] && !(f & 8))))) {
			ran = 1;
			if (a[1]) {	/* {} may be a part of a word */
				char *o[12], *x = e; u32 l = strlen(a[1]);
				for (i = 0; i < c; i++) { const char *z = v[i], *m; o[i] = x; while (x < b + 4094 && *z) if (l && (m = strstr(z, a[1])) == z) { for (m = w[c]; *m && x < b + 4094; ) *x++ = *m++; z += l; } else *x++ = *z++; *x++ = 0; if (x > b + 4094) return bad("the line is too long"); }
				o[c] = NULL; if (run(o)) ret = 123;
			}
			else { for (i = 0; i < c; i++) w[i] = v[i]; w[c + n] = NULL; if (f & 16) { for (k = 0; k < c + n; k++) pf("%s ", w[k]); pc('\n'); } if (run(w)) ret = 123; }
			n = 0; e = b;
		}
	}
	return ret;
}
/* ---- checksums ---- */
static u32 ror(u32 x, int n) { return x >> n | x << (32 - n); }
const u32 shak[64 + 8] = {	/* fractions of cube roots of primes; then of square roots */
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
	0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
void sha256(u32 *h, const u8 *p)
{
	u32 w[16], s[8], i, a, b; memcpy(s, h, 32);
	for (i = 0; i < 64; i++) {
		if (i < 16) w[i] = p[4 * i] << 24 | p[4 * i + 1] << 16 | p[4 * i + 2] << 8 | p[4 * i + 3];
		else { u32 x = w[(i + 1) & 15], y = w[(i + 14) & 15]; w[i & 15] += w[(i + 9) & 15] + (ror(x, 7) ^ ror(x, 18) ^ x >> 3) + (ror(y, 17) ^ ror(y, 19) ^ y >> 10); }
		a = s[7] + (ror(s[4], 6) ^ ror(s[4], 11) ^ ror(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + shak[i] + w[i & 15];
		b = (ror(s[0], 2) ^ ror(s[0], 13) ^ ror(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
		memmove(s + 1, s, 28); s[4] += a; s[0] = a + b;
	}
	for (i = 0; i < 8; i++) h[i] += s[i];
}
static const u32 md5k[64] = {
	0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
	0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
	0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
	0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };
static void md5(u32 *h, const u8 *p)
{
	static const u8 r[] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 }; u32 a = h[0], b = h[1], c = h[2], d = h[3], i, f, g, w;
	for (i = 0; i < 64; i++) {
		if (i < 16) f = (b & c) | (~b & d), g = i; else if (i < 32) f = (d & b) | (~d & c), g = (5 * i + 1) & 15; else if (i < 48) f = b ^ c ^ d, g = (3 * i + 5) & 15; else f = c ^ (b | ~d), g = 7 * i & 15;
		w = p[4 * g] | p[4 * g + 1] << 8 | p[4 * g + 2] << 16 | p[4 * g + 3] << 24;
		f += a + md5k[i] + w; a = d; d = c; c = b; b += ror(f, 32 - r[i / 16 * 4 + (i & 3)]);
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}
static void digest(int sha, char *o)	/* of the input, as text */
{
	u32 h[8], len, k; u8 b[64]; int n, ch;
	if (sha) memcpy(h, shak + 64, 32); else h[0] = 0x67452301, h[1] = 0xefcdab89, h[2] = 0x98badcfe, h[3] = 0x10325476;
	for (len = n = 0; (ch = gc()) >= 0; len++) { b[n++] = ch; if (n == 64) { if (sha) sha256(h, b); else md5(h, b); n = 0; } }
	b[n++] = 0x80; if (n > 56) { memset(b + n, 0, 64 - n); if (sha) sha256(h, b); else md5(h, b); n = 0; }
	memset(b + n, 0, 64 - n); for (k = 0; k < 4; k++) b[sha ? 63 - k : 56 + k] = len << 3 >> 8 * k; b[sha ? 59 : 60] = len >> 29;
	if (sha) sha256(h, b); else md5(h, b);
	for (k = 0; k < (sha ? 32u : 16u); k++) { u32 x = h[k / 4] >> 8 * (sha ? 3 - k % 4 : k % 4); *o++ = "0123456789abcdef"[x >> 4 & 15]; *o++ = "0123456789abcdef"[x & 15]; }
	*o = 0;
}
int sum_main(int c, char **v)	/* md5sum, sha256sum */
{
	int sha = me[0] == 's', i = 0, r, ret = 0; char sum[68]; u32 f = opts(&c, &v, "bc", NULL);
	while ((r = input(c, v, &i))) {
		if (r < 0) { ret = 1; continue; }
		if (f & 2) {		/* a list of sums and names */
			u32 n; char *l = readall(rfd, &n, NULL), *p, *e; if (!l) return fail("the list", 12);
			for (p = l; *p; p = e + 1) { char *name; int k = 0; if ((e = strchr(p, '\n'))) *e = 0; else e = p + strlen(p) - 1; if (!(name = strchr(p, ' '))) continue; *name++ = 0; name++; if (input(1, &name, &k) < 0) { ret = 1; continue; } digest(sha, sum); k = strcmp(sum, p); pf("%s: %s\n", name, k ? "FAILED" : "OK"); if (k) ret = 1; if (e < p) break; }
			continue;
		}
		digest(sha, sum); pf("%s  %s\n", sum, c ? v[i - 1] : "-");
	}
	return ret;
}
int base64_main(int c, char **v)
{
	static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; u32 f = opts(&c, &v, "dw:", NULL), a = 0; int i = 0, ch, k = 0, col = 0;
	if (input(c > 1 ? 1 : c, v, &i) < 0) return 1;
	if (f & 1) { while ((ch = gc()) >= 0 && ch != '=') { const char *q = ch ? strchr(T, ch) : NULL; if (!q || !*q) continue; a = a << 6 | (q - T); if ((k += 6) >= 8) k -= 8, pc(a >> k & 255); } return 0; }
	while ((ch = gc()) >= 0) { a = a << 8 | ch; if (++k == 3) { for (k = 18; k >= 0; k -= 6) pc(T[a >> k & 63]); k = 0; if ((col += 4) == 76) pc('\n'), col = 0; } }
	if (k) { a <<= 8 * (3 - k); pc(T[a >> 18 & 63]); pc(T[a >> 12 & 63]); pc(k == 2 ? T[a >> 6 & 63] : '='); pc('='); col = 1; }
	if (col) pc('\n');
	return 0;
}
#ifndef APPS	/* not in ../cc */
#include "more.c"
#endif
