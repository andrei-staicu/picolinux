/* the smaller ones of the usual commands; included by text.c, whose input they use */
extern const char ALL[];
static char *all(u32 *n) { char *b; flush(); b = readall(rfd, n, NULL); if (!b) { fail(me, 12); sys(NR_exit, 1); } return b; }
static void turn(char *b, u32 n) { u32 i; for (i = 0; i < n / 2; i++) { char t = b[i]; b[i] = b[n - 1 - i]; b[n - 1 - i] = t; } }
int tac_main(int c, char **v)
{
	int i = 0, r, ret = 0; u32 n, e, s;
	while ((r = input(c - 1, v + 1, &i))) {
		char *b; if (r < 0) { ret = 1; continue; }
		b = all(&n); for (e = n; e; e = s) { for (s = e - 1; s && b[s - 1] != '\n'; s--) ; for (r = s; r < (int)e; r++) pc(b[r]); }
	}
	return ret;
}
int rev_main(int c, char **v)
{ int i = 0, r, ret = 0; long n; while ((r = input(c - 1, v + 1, &i))) { if (r < 0) { ret = 1; continue; } while ((n = getln()) >= 0) turn(LB, n), pf("%s\n", LB); } return ret; }
int nl_main(int c, char **v)
{
	const char *a[1] = { "t" }; int i = 0, r, ret = 0; u32 k = 0; opts(&c, &v, "b:", a);
	while ((r = input(c, v, &i))) { if (r < 0) { ret = 1; continue; } while (getln() >= 0) if (LB[0] || a[0][0] == 'a') pf("%6u\t%s\n", ++k, LB); else ps("       \n"); }
	return ret;
}
int fold_main(int c, char **v)
{
	const char *a[1] = { "80" }; int i = 0, r, ch, ret = 0; u32 f = opts(&c, &v, "w:sb", a), w = num(a[0], NULL), n, k; if (!w || w >= LBLEN) w = 80;
	while ((r = input(c, v, &i))) {
		if (r < 0) { ret = 1; continue; }
		for (n = 0; (ch = gc()) >= 0; ) {
			if (ch != '\n' && n == w) { for (k = n; f & 2 && k && LB[k - 1] != ' '; k--) ; if (!k) k = n; LB[n] = 0; { char x = LB[k]; LB[k] = 0; pf("%s\n", LB); LB[k] = x; } memmove(LB, LB + k, n - k); n -= k; }
			if (ch == '\n') LB[n] = 0, pf("%s\n", LB), n = 0; else LB[n++] = ch;
		}
		LB[n] = 0; ps(LB);
	}
	return ret;
}
int strings_main(int c, char **v)
{
	const char *a[1] = { "4" }; int i = 0, r, ch, ret = 0; u32 min, n; opts(&c, &v, "n:a", a); min = num(a[0], NULL); if (min > 200 || !min) min = 4;
	while ((r = input(c, v, &i))) { if (r < 0) { ret = 1; continue; } for (n = 0; ; ) { ch = gc(); if (ch == '\t' || (ch >= 32 && ch < 127)) { if (n < min) { LB[n++] = ch; if (n == min) LB[n] = 0, ps(LB); } else pc(ch); continue; } if (n >= min) pc('\n'); n = 0; if (ch < 0) break; } }
	return ret;
}
int shuf_main(int c, char **v)
{
	const char *a[2] = { NULL, NULL }; u32 f = opts(&c, &v, "n:i:e", a), n, k = 0, i, max = a[0] ? num(a[0], NULL) : ~0u, x; char *b, **l; int r = 0, fd = sys(NR_open, "/dev/urandom", 0, 0);
	if (a[1]) { u32 lo = num(a[1], (const char **)&b), hi = num(b + 1, NULL); if (*b != '-' || hi < lo || hi - lo > 20000) return usage(); k = hi - lo + 1; l = (char **)sys(NR_mmap2, 0, 4 * k, 3, 0x22, -1, 0); if (BADPTR(l)) return fail(me, 12); for (i = 0; i < k; i++) l[i] = (char *)(lo + i); }
	else if (f & 4) l = v, k = c;
	else {
		if (input(c, v, &r) < 0) return 1;
		b = all(&n); for (i = 0; i < n; i++) k += b[i] == '\n'; if (n && b[n - 1] != '\n') k++;
		if (!k) return 0;
		l = (char **)sys(NR_mmap2, 0, 4 * k, 3, 0x22, -1, 0); if (BADPTR(l)) return fail(me, 12);
		for (i = 0; i < k; i++) { l[i] = b; while (*b && *b != '\n') b++; *b++ = 0; }
	}
	for (i = 0; i < k && i < max; i++) { char *t; sys(NR_read, fd, &x, 4); x = i + x % (k - i); t = l[i]; l[i] = l[x]; l[x] = t; if (a[1]) pf("%u\n", (u32)l[i]); else pf("%s\n", l[i]); }
	return 0;
}
/* two or more files side by side: a buffer for each */
struct in { int fd; u32 at, n; u8 eof, b[250]; };
static int inc(struct in *x) { if (x->at == x->n) { long r = x->eof ? 0 : sys(NR_read, x->fd, x->b, sizeof x->b); if (r <= 0) { x->eof = 1; return -1; } x->n = r; x->at = 0; } return x->b[x->at++]; }
static int inopen(struct in *x, const char *f) { x->at = x->n = x->eof = 0; x->fd = strcmp(f, "-") ? sys(NR_open, f, 0, 0) : 0; return x->fd < 0 ? fail(f, x->fd) : 0; }
static int inline_(struct in *x, char *b, u32 max) { u32 n = 0; int c = inc(x); if (c < 0) return 0; for (; c >= 0 && c != '\n'; c = inc(x)) if (n < max - 1) b[n++] = c; b[n] = 0; return 1; }
int paste_main(int c, char **v)
{
	const char *a[1] = { "\t" }; u32 f = opts(&c, &v, "d:s", a); struct in *x; int i, k = 0; u32 dn = strlen(a[0]); char d[8]; u8 at[24]; if (c < 1 || c > 24) return usage();
	for (i = 0; a[0][i] && k < 8; i++) { d[k] = a[0][i]; if (d[k] == '\\' && a[0][i + 1]) { i++; d[k] = a[0][i] == 'n' ? '\n' : a[0][i] == 't' ? '\t' : a[0][i]; } k++; }
	if (!k) d[k++] = 0; dn = k;
	x = (struct in *)sys(NR_mmap2, 0, c * sizeof *x, 3, 0x22, -1, 0); if (BADPTR(x)) return fail(me, 12);
	for (i = 0, k = -1; i < c; i++) { if (inopen(x + i, v[i])) return 1; at[i < 24 ? i : 23] = x[i].fd || k < 0 ? i : k; if (!x[i].fd && k < 0) k = i; }	/* several - share the input */
	if (f & 2) { for (i = 0; i < c; i++) { for (k = 0; inline_(x + at[i], LB, LBLEN); k++) { if (k && d[(k - 1) % dn]) pc(d[(k - 1) % dn]); ps(LB); } pc('\n'); } return 0; }
	for (;;) {
		int any = 0, due = 0;
		for (i = 0; i < c; i++) { if (i) due++; if (!inline_(x + at[i], LB, LBLEN)) continue; if (!any) { int j; any = 1; for (j = 0; j < due; j++) if (d[j % dn]) pc(d[j % dn]); } else { int j; for (j = i - due; j < i; j++) if (d[j % dn]) pc(d[j % dn]); } due = 0; ps(LB); }
		if (!any) return 0;
		for (k = c - 1 - due; k < c - 1; k++) if (d[k % dn]) pc(d[k % dn]);
		pc('\n');
	}
}
int comm_main(int c, char **v)
{
	u32 f = opts(&c, &v, "123i", NULL); struct in *x; int p, q, k; char *a = LB, *b = LB + 500; if (c != 2) return usage();
	x = (struct in *)sys(NR_mmap2, 0, 2 * sizeof *x, 3, 0x22, -1, 0); if (BADPTR(x)) return fail(me, 12);
	if (inopen(x, v[0]) || inopen(x + 1, v[1])) return 1;
	p = inline_(x, a, 500); q = inline_(x + 1, b, 500);
	while (p || q) {
		k = !p ? 1 : !q ? -1 : strcmp(a, b); k = k < 0 ? 0 : k > 0 ? 1 : 2;
		if (!(f >> k & 1)) { if (k && !(f & 1)) pc('\t'); if (k == 2 && !(f & 2)) pc('\t'); pf("%s\n", k == 1 ? b : a); }
		if (k != 1) p = inline_(x, a, 500);
		if (k) q = inline_(x + 1, b, 500);
	}
	return 0;
}
int split_main(int c, char **v)
{
	const char *a[3] = { "1000", NULL, "2" }, *e; u32 lines, bytes = 0, n = 0, k, done = 0, dg; int i = 0, ch, fd = -1; char name[80]; const char *pre; u32 f = opts(&c, &v, "l:b:a:d", a);
	lines = num(a[0], NULL); dg = num(a[2], NULL); if (a[1]) { bytes = num(a[1], &e); if ((*e | 32) == 'k') bytes *= 1024; if ((*e | 32) == 'm') bytes *= 1048576; }
	pre = c > 1 ? v[1] : "x"; if (strlen(pre) > 60 || !lines || !dg || dg > 6 || (a[1] && !bytes)) return usage();
	if (input(c ? 1 : 0, v, &i) < 0) return 1;
	while ((ch = gc()) >= 0) {
		if (fd < 0) { u32 base = f & 8 ? 10 : 26; memcpy(name, pre, strlen(pre)); for (i = dg, k = n++; i--; k /= base) name[strlen(pre) + i] = (f & 8 ? '0' : 'a') + k % base; if (k) return bad("too many files"); name[strlen(pre) + dg] = 0; if ((fd = sys(NR_open, name, 01101, 0644)) < 0) return fail(name, fd); ofd = fd; done = 0; }
		pc(ch); done += bytes || ch == '\n'; if (done == (bytes ? bytes : lines)) flush(), sys(NR_close, fd), fd = -1, ofd = 1;
	}
	flush(); ofd = 1; return 0;
}
int column_main(int c, char **v)	/* -t: a table; else as many columns as fit */
{
	const char *a[1] = { NULL }; u32 f = opts(&c, &v, "ts:", a), n, i, k, l, w[24] = { 0 }, max = 0, cnt = 0; char *b; int r = 0; if (input(c > 1 ? 1 : c, v, &r) < 0) return 1;
	b = all(&n);
	#define SEP(x) (a[0] ? strchr(a[0], x) != NULL : (x) == ' ' || (x) == '\t')
	if (f & 1) for (r = 0; r < 2; r++) for (i = 0; i < n; i++) {
		for (k = 0; i < n && b[i] != '\n'; k++) {
			while (!a[0] && i < n && SEP(b[i])) i++;
			if (i == n || b[i] == '\n') break;
			for (l = 0; i + l < n && b[i + l] != '\n' && !SEP(b[i + l]); l++) if (r) pc(b[i + l]);
			if (!r && k < 24 && l > w[k]) w[k] = l;
			i += l; if (a[0] && i < n && b[i] != '\n') i++;
			for (l = r && i < n && b[i] != '\n' ? (k < 24 ? w[k] : 0) + 2 - l : 0; l; l--) pc(' ');
		}
		if (r) pc('\n');
	}
	else {
		for (i = l = 0; i < n; i++) if (b[i] == '\n') { if (l) cnt++; if (l > max) max = l; l = 0; } else l++;
		k = width(1); if (!k) k = 80; max = (max / 8 + 1) * 8; r = k / max; if (r < 1) r = 1;
		k = (cnt + r - 1) / r;		/* rows; the names go down the columns */
		for (i = 0; i < k; i++) { u32 row = 0; char *q = b; for (l = 0; q < b + n; ) { char *e = q; while (e < b + n && *e != '\n') e++; if (e > q) { if (l % k == i) { u32 x = e - q; while (q < e) pc(*q++); row = l + k < cnt; if (row) while (x < max) pc('\t'), x = (x / 8 + 1) * 8; } l++; } q = e + 1; } pc('\n'); }
	}
	return 0;
}
int od_main(int c, char **v)	/* od -c, od -An -tx1; xxd, xxd -p, xxd -r -p */
{
	int x = me[0] == 'x', i = 0, ch, k; const char *a[4] = { NULL, NULL, NULL, NULL }; u32 f = x ? opts(&c, &v, "prl:c:s:", a) : opts(&c, &v, "cbvxA:t:N:j:", a), at = 0, n, w, max; u8 b[32]; const char *t = a[1];
	if (input(c ? 1 : 0, v, &i) < 0) return 1;
	if (x && f & 2) {	/* back to bytes */
		u32 y = 0, h = 0; while ((ch = gc()) >= 0) { if (!(f & 1)) { while (ch >= 0 && ch != ':') ch = gc(); h = 0; for (n = 0; (ch = gc()) >= 0 && ch != '\n'; ) { if (ch == ' ') { if (++n > 1 && h) break; continue; } n = 0; k = lower(ch); y = y << 4 | (k > '9' ? k - 87 : k - 48); h++; if (!(h & 1)) pc(y & 255); } while (ch >= 0 && ch != '\n') ch = gc(); continue; } k = lower(ch); if (!((k >= '0' && k <= '9') || (k >= 'a' && k <= 'f'))) continue; y = y << 4 | (k > '9' ? k - 87 : k - 48); if (++h % 2 == 0) pc(y & 255); } return 0; }
	max = x ? a[0] ? num(a[0], NULL) : ~0u : a[2] ? num(a[2], NULL) : ~0u; w = x && f & 1 ? 30 : x && a[1] ? num(a[1], NULL) : 16; if (!w || w > 32) w = 16;
	if (!x && a[3]) for (at = 0; at < num(a[3], NULL) && gc() >= 0; at++) ;
	for (; ; at += n) {
		for (n = 0; n < w && at + n < max && (ch = gc()) >= 0; n++) b[n] = ch;
		if (x) {
			if (!n) return 0;
			if (f & 1) { for (i = 0; i < (int)n; i++) pf("%02x", b[i]); pc('\n'); continue; }
			pf("%08x: ", at); for (i = 0; i < (int)w; i++) { if (i < (int)n) pf("%02x", b[i]); else ps("  "); if (i & 1) pc(' '); } pc(' ');
			for (i = 0; i < (int)n; i++) pc(b[i] >= 32 && b[i] < 127 ? b[i] : '.'); pc('\n'); continue;
		}
		if (!a[0] || a[0][0] != 'n') { if (a[0] && a[0][0] == 'x') pf("%06x", at); else if (a[0] && a[0][0] == 'd') pf("%07u", at); else pf("%07o", at); }
		if (!n) { if (!a[0] || a[0][0] != 'n') pc('\n'); return 0; }
		if (f & 1 || (t && t[0] == 'c')) for (i = 0; i < (int)n; i++) { static const char e[] = "\0000\aa\bb\tt\nn\vv\ff\rr"; const char *q = NULL; for (k = 0; k < 16; k += 2) if ((u8)e[k] == b[i]) q = e + k; if (q) pf("  \\%c", q[1]); else if (b[i] >= 32 && b[i] < 127) pf("   %c", b[i]); else pf(" %03o", b[i]); }
		else if (f & 2 || (t && t[0] == 'o' && t[1] == '1')) for (i = 0; i < (int)n; i++) pf(" %03o", b[i]);
		else if (t && t[1] == '1') for (i = 0; i < (int)n; i++) { if (t[0] == 'x') pf(" %02x", b[i]); else if (t[0] == 'u') pf(" %3u", b[i]); else pf(" %4d", (signed char)b[i]); }
		else { if (n & 1) b[n] = 0; for (i = 0; i < (int)n; i += 2) pf(f & 8 || (t && t[0] == 'x') ? " %04x" : " %06o", b[i] | b[i + 1] << 8); }
		pc('\n');
	}
}
/* ---- expr ---- */
static char **xv; static int xe(int level, char *o);		/* the value as text in o, 128 bytes; 0 right */
static int whole(const char *s, int *v) { int neg = *s == '-'; const char *e; if (!s[neg]) return 0; *v = num(s + neg, &e); if (neg) *v = -*v; return !*e && s[neg] >= '0' && s[neg] <= '9'; }
static void wrong(const char *m) { bad(m); sys(NR_exit, 2); }
static void number(char *o, int v) { char b[12], *p = b + 11; u32 u = v < 0 ? -v : v; *p = 0; do *--p = '0' + u % 10; while (u /= 10); if (v < 0) *--p = '-'; memcpy(o, p, strlen(p) + 1); }
static int xop(const char *k, int *level)	/* which operator; how strong */
{ static const char ops[] = "\1|\0\2&\0\3=\0\3==\0\3!=\0\3<\0\3<=\0\3>\0\3>=\0\4+\0\4-\0\5*\0\5/\0\5%\0\6:\0"; const char *q; int n = 1; if (k) for (q = ops; *q; q += strlen(q) + 1, n++) if (!strcmp(q + 1, k)) { *level = *q; return n; } return 0; }
static int cut(char *o, const char *s, u32 n) { if (n > 127) n = 127; memmove(o, s, n); o[n] = 0; return 0; }
static void matched(char *o, const char *s, const char *re)
{
	const char *e, *q; char p[130]; int grp = strstr(re, "\\(") != NULL; p[0] = '^'; cut(p + 1, re, strlen(re)); ic_ = 0;
	if (compile(re[0] == '^' ? re : p, LB, 300, 0, 0)) wrong("cannot use this pattern");
	q = search(LB, s, s, &e); if (grp) cut(o, q && CAP[1] ? CAP[0] : "", q && CAP[1] ? CAP[1] - CAP[0] : 0); else number(o, q ? e - q : 0);
}
static void prim(char *o)
{
	char *w = *xv; if (!w) wrong("syntax error"); xv++;
	if (!strcmp(w, "(")) { xe(1, o); if (!*xv || strcmp(*xv, ")")) wrong("syntax error"); xv++; return; }
	if (!strcmp(w, "length") && *xv) { prim(o); number(o, strlen(o)); return; }
	if (!strcmp(w, "substr") && *xv) { char b[128]; int p, n; prim(o); prim(b); if (!whole(b, &p)) p = 0; prim(b); if (!whole(b, &n)) n = 0; if (p < 1 || n < 1 || p > (int)strlen(o)) o[0] = 0; else { if (n > (int)strlen(o + p - 1)) n = strlen(o + p - 1); cut(o, o + p - 1, n); } return; }
	if (!strcmp(w, "index") && *xv) { char b[128]; int i; prim(o); prim(b); for (i = 0; o[i] && !strchr(b, o[i]); i++) ; number(o, o[i] ? i + 1 : 0); return; }
	if (!strcmp(w, "match") && *xv) { char *b = LB + 400, c[128]; prim(o); prim(c); memcpy(b, o, 128); matched(o, b, c); return; }
	cut(o, w, strlen(w));
}
static int nought(const char *s) { int v; return !*s || (whole(s, &v) && !v); }
static int xe(int level, char *o)
{
	char b[128]; int k, l, x, y, z;
	prim(o);
	while ((k = xop(*xv, &l)) && l >= level) {	/* a stronger one behind it is done first */
		xv++; xe(l + 1, b); z = whole(o, &x) & whole(b, &y);
		if (k == 1) { if (nought(o)) cut(o, nought(b) ? "0" : b, 127 < strlen(b) ? 127 : strlen(nought(b) ? "0" : b)); continue; }
		if (k == 2) { if (nought(o) || nought(b)) cut(o, "0", 1); continue; }
		if (k == 15) { memcpy(LB + 400, o, 128); matched(o, LB + 400, b); continue; }
		if (k < 10) { int d = z ? x < y ? -1 : x > y : strcmp(o, b); number(o, k < 5 ? !d : k == 5 ? !!d : k == 6 ? d < 0 : k == 7 ? d <= 0 : k == 8 ? d > 0 : d >= 0); continue; }
		if (!z) wrong("non-integer argument");
		if (k > 12 && !y) wrong("division by zero");
		number(o, k == 10 ? x + y : k == 11 ? x - y : k == 12 ? x * y : k == 13 ? x / y : x % y);
	}
	return 0;
}
int expr_main(int c, char **v) { char o[128]; if (c < 2) return usage(); xv = v + 1; xe(1, o); if (*xv) wrong("syntax error"); pf("%s\n", o); return nought(o); }
/* ---- files and the system ---- */
int mktemp_main(int c, char **v)
{
	const char *a[1] = { NULL }; u32 f = opts(&c, &v, "dqutp:", a), i, k, l; char *const o = LB, *t; const char *n = c ? v[0] : "tmp.XXXXXX", *d = a[0] ? a[0] : c && !(f & 8) ? NULL : "/tmp"; long r; u8 x[16]; int fd;
	k = d ? strlen(d) : 0; l = strlen(n); if (k + l > 250) return fail(n, 36); if (d) memcpy(o, d, k), o[k++] = '/'; memcpy(o + k, n, l + 1);
	for (t = o + k + l; t > o && t[-1] != 'X'; t--) ; for (i = 0; t - i > o && t[-1 - (int)i] == 'X' && i < 16; i++) ; if (i < 3) return bad("the name needs XXX or more");
	for (l = 0; l < 20; l++) {
		fd = sys(NR_open, "/dev/urandom", 0, 0); sys(NR_read, fd, x, 16); sys(NR_close, fd);
		for (k = 0; k < i; k++) t[-1 - (int)k] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"[x[k] % 62];
		if (f & 4) r = 0; else if (f & 1) r = sys(NR_mkdir, o, 0700); else if ((r = sys(NR_open, o, 0302, 0600)) >= 0) sys(NR_close, r);
		if (r >= 0) { pf("%s\n", o); return 0; } if (r != -17) return fail(o, r);
	}
	return 1;
}
int truncate_main(int c, char **v)
{
	const char *a[2] = { NULL, NULL }, *e, *p; u32 f = opts(&c, &v, "s:cr:", a), n; int i, fd, ret = 0; struct stat64 st; long r; if (!c || !a[0]) return usage();
	p = a[0]; if (*p == '+' || *p == '-') p++; n = num(p, &e); if ((*e | 32) == 'k') n *= 1024; if ((*e | 32) == 'm') n *= 1048576;
	for (i = 0; i < c; i++) { if ((fd = sys(NR_open, v[i], f & 2 ? 1 : 0101, 0644)) < 0) { if (!(f & 2)) ret = fail(v[i], fd); continue; } sys(197, fd, &st); r = sys(194, fd, 0, p == a[0] ? n : a[0][0] == '+' ? (u32)st.size + n : (u32)st.size > n ? (u32)st.size - n : 0, 0); if (r < 0) ret = fail(v[i], r); sys(NR_close, fd); }
	return ret;
}
int chown_main(int c, char **v) { int i, r = 0; struct stat64 st; opts(&c, &v, "RhfvL", NULL); if (c < 2) return usage(); for (i = 1; i < c; i++) if (sys(NR_lstat64, v[i], &st) < 0) r = fail(v[i], 2); return r; }	/* everything belongs to root here */
int mkfifo_main(int c, char **v) { int i, ret = 0; long r; if (c < 2) return usage(); for (i = 1; i < c; i++) if ((r = sys(14, v[i], 010644, 0)) < 0) ret = fail(v[i], r); return ret; }
#define nd ((u32 *)(scratch + 1000))[0]
#define nf ((u32 *)(scratch + 1000))[1]
static void branch(char *path, u32 n, char *lead, u32 k, u32 f, u32 deep)
{
	char name[NAMELEN] = "", next[NAMELEN]; struct stat64 st; int more = nextname(path, f & 1 ? ALL : NULL, name, name), color = f & 16;
	while (more > 0) {
		u32 l = strlen(name); int dir, lnk; more = nextname(path, f & 1 ? ALL : NULL, name, next); if (n + l > 250) return;
		path[n] = '/'; memcpy(path + n + 1, name, l + 1); if (sys(NR_lstat64, path, &st) < 0) memset(&st, 0, sizeof st); dir = ISDIR(st.mode); lnk = ISLNK(st.mode);
		if (dir) nd++; if (dir || !(f & 2)) {
			if (!dir) nf++;
			lead[k] = 0; ps(lead); ps(more > 0 ? "\342\224\234\342\224\200\342\224\200 " : "\342\224\224\342\224\200\342\224\200 ");
			if (color && (dir || lnk || st.mode & 0111)) pf("\033[1;3%cm%s\033[0m", dir ? '4' : lnk ? '6' : '2', name); else ps(name);
			if (lnk) { long r = sys(NR_readlink, path, LB + 600, 200); LB[600 + (r > 0 ? r : 0)] = 0; pf(" -> %s", LB + 600); } pc('\n');
		}
		if (dir && k < 60 && deep) { u32 m = more > 0 ? 6 : 4; memcpy(lead + k, more > 0 ? "\342\224\202   " : "    ", m); branch(path, n + 1 + l, lead, k + m, f, deep - 1); }
		path[n] = 0; memcpy(name, next, sizeof name);
	}
}
int tree_main(int c, char **v)
{
	const char *a[1] = { NULL }; u32 f = opts(&c, &v, "adL:C", a) & 3, n; int i; char lead[80]; if (width(1)) f |= 16;
	for (i = 0; i < c || !i; i++) { const char *d = c ? v[i] : "."; n = strlen(d); if (n > 200) return fail(d, 36); memcpy(LB, d, n + 1); pf(f & 16 ? "\033[1;34m%s\033[0m\n" : "%s\n", d); while (n > 1 && LB[n - 1] == '/') LB[--n] = 0; branch(LB, n, lead, 0, f, a[0] ? num(a[0], NULL) - 1 : 8); }
	pf("\n%u director%s", nd, nd == 1 ? "y" : "ies"); if (!(f & 2)) pf(", %u file%s", nf, nf == 1 ? "" : "s"); pc('\n'); return 0;
}
int cal_main(int c, char **v)
{
	char b[80]; struct ts t; struct when w; int mo, y, i, k, n, one = 1, today; u32 f = opts(&c, &v, "my", NULL), mon = f & 1; static const char wd[] = "Su Mo Tu We Th Fr Sa Su";
	sys(NR_clock_gettime, 0, &t); when(t.s, tzrule(b), &w); mo = w.mo; y = w.y; if (c == 2) mo = num(v[0], NULL), y = num(v[1], NULL); else if (c == 1) y = num(v[0], NULL), one = 0; if (f & 2) one = 0;
	if (mo < 1 || mo > 12 || y < 1600 || y > 9999) return usage();
	if (!one) mo = 1;
	do {
		struct when m = w; m.mo = mo; m.y = y; stamp("      %b %Y\n", 0, &m); for (i = 0; i < 20; i++) pc(wd[i + 3 * mon]); pc('\n');
		k = (days(y, mo, 1) + 4 - mon + 700000) % 7; n = days(y + mo / 12, mo % 12 + 1, 1) - days(y, mo, 1); today = y == w.y && mo == w.mo && term(1, NULL) ? w.d : 0;
		for (i = 0; i < 3 * k; i++) pc(' ');
		for (i = 1; i <= n; i++) { pf(i == today ? "\033[7m%2d\033[0m" : "%2d", i); pc((k + i) % 7 && i < n ? ' ' : '\n'); }
	} while (!one && ++mo < 13 && (pc('\n'), 1));
	return 0;
}
int lscpu_main(int c, char **v)
{
	(void)c; (void)v;
	pf("Architecture:        armv8-m (Thumb-2)\nByte Order:          Little Endian\nCPU(s):              2\nLinux runs on:       core 0; core 1 is the USB, Wi-Fi and SSH side\nVendor:              Arm\nModel name:          Cortex-M33 r1p0, in an RP2350 (chip %u)\nCPU MHz:             150\nRAM:                 520 KiB in the chip\nFlash:               4 MiB, programs run in place\nFlags:               thumb fpv5-sp dsp\n", R32(0x40000000) >> 28); return 0;
}
int lsblk_main(int c, char **v)
{ (void)c; (void)v; ps("NAME   MAJ:MIN  SIZE RO TYPE MOUNTPOINTS\nflash           4.0M  0 rom\n|-boot          512K  1 part \n|-linux         896K  1 part \n|-libc          128K  1 part \n|-root  31:0    512K  1 part /\n`-data  31:1    2.0M  0 part /data /etc /root\n"); return 0; }
#include "../boot/crypto/monocypher-ed25519.h"
int sha512_main(int c, char **v)
{
	int i = 0, r, k, ch, ret = 0; opts(&c, &v, "b", NULL);
	while ((r = input(c, v, &i))) { crypto_sha512_ctx x; u8 h[64]; if (r < 0) { ret = 1; continue; } crypto_sha512_init(&x); for (k = 0; (ch = gc()) >= 0; ) { LB[k++] = ch; if (k == 128) crypto_sha512_update(&x, (u8 *)LB, 128), k = 0; } crypto_sha512_update(&x, (u8 *)LB, k); crypto_sha512_final(&x, h); for (k = 0; k < 64; k++) pf("%02x", h[k]); pf("  %s\n", c ? v[i - 1] : "-"); }
	return ret;
}
int stty_main(int c, char **v)
{
	struct termios t; u16 ws[4] = { 0 }; int i, on; long r; const char *w; static const struct { char n[8]; u8 where; u16 bit; } b[] = { { "echo", 3, 8 }, { "icanon", 3, 2 }, { "isig", 3, 1 }, { "iexten", 3, 32768 }, { "icrnl", 0, 256 }, { "ixon", 0, 1024 }, { "opost", 1, 1 }, { "onlcr", 1, 4 } };
	if ((r = sys(NR_ioctl, 0, 0x5401, &t)) < 0) return fail("standard input", 25);
	sys(NR_ioctl, 0, 0x5413, ws);
	if (c > 1 && !strcmp(v[1], "size")) { pf("%u %u\n", ws[0], ws[1]); return 0; }
	if (c > 1 && !strcmp(v[1], "-g")) { pf("%x:%x:%x:%x\n", t.i, t.o, t.c, t.l); return 0; }
	if (c < 2 || !strcmp(v[1], "-a")) { pf("rows %u; columns %u;\n", ws[0], ws[1]); for (i = 0; i < 8; i++) { u32 x = b[i].where == 3 ? t.l : b[i].where ? t.o : t.i; pf(x & b[i].bit ? "%s " : "-%s ", b[i].n); } pc('\n'); return 0; }
	for (i = 1; i < c; i++) {
		u32 k, *x; w = v[i]; on = *w != '-'; if (!on) w++;
		if (*w >= '0' && *w <= '9' && strchr(w, ':')) { const char *q = w; u32 *p[] = { &t.i, &t.o, &t.c, &t.l }; for (k = 0; k < 4; k++) { u32 n = 0; for (; *q && *q != ':'; q++) n = n * 16 + (*q > '9' ? *q - 87 : *q - 48); *p[k] = n; if (*q) q++; } continue; }
		if (!strcmp(w, "sane") || (!strcmp(w, "raw") && !on) || (!strcmp(w, "cooked") && on)) { t.l |= 8 | 2 | 1 | 32768; t.i |= 256 | 1024; t.o |= 5; continue; }
		if (!strcmp(w, "raw") || !strcmp(w, "cooked")) { t.l &= ~(8 | 2 | 1 | 32768); t.i &= ~(256 | 1024); t.o &= ~1; t.cc[6] = 1; t.cc[5] = 0; continue; }
		if ((!strcmp(w, "rows") || !strcmp(w, "cols") || !strcmp(w, "columns")) && i + 1 < c) { ws[w[0] == 'c'] = num(v[++i], NULL); sys(NR_ioctl, 0, 0x5414, ws); continue; }
		if (!strcmp(w, "min") && i + 1 < c) { t.cc[6] = num(v[++i], NULL); continue; } if (!strcmp(w, "time") && i + 1 < c) { t.cc[5] = num(v[++i], NULL); continue; }
		for (k = 0; k < 8 && strcmp(b[k].n, w); k++) ;
		if (k == 8) return fail(v[i], 22);
		x = b[k].where == 3 ? &t.l : b[k].where ? &t.o : &t.i; if (on) *x |= b[k].bit; else *x &= ~(u32)b[k].bit;
	}
	r = sys(NR_ioctl, 0, 0x5403, &t); return r < 0 ? fail("stty", r) : 0;
}
