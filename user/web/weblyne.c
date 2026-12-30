/* WebLyne: a small browser for the terminal. Text, links and forms, http and https; no JavaScript, no cookies.
 *	weblyne [URL | FILE]		in a terminal: keys and mouse, `h` tells which
 *	weblyne -d URL | FILE | -	prints the page as text, with the links numbered below
 * curl fetches a page, in a process of its own; what arrives is read piece by piece, and only the text and the
 * addresses are kept, in pages of 4 KB. So the length of a page's HTML does not matter, only that of its text.
 * Nothing that a page contains reaches the terminal as a command: control characters end here. */
#include "../pico.h"
#define NPAGE 48				/* 192 KB of text and addresses at most */
#define TAGLEN 1000
#define URLLEN 480				/* what curl takes */
/* The text: characters, '\n', and these. Some are followed by a byte or two that are never below 0x40. */
enum { ITEM = 1, OFF, BOLD, THIN, IN, PRE, FLOW, HEAD, PLAIN, COL = 11, HEAD3, CODE = 14, PROSE, FIELD, RULE };	/* ITEM and FIELD: number in two bytes; IN: indentation; COL: the next cell, which column it is and where that begins */
struct item { struct item *next; u8 kind, form, on; const char *a, *b; u32 at; };	/* a link: a is its address. Otherwise a field: name and value */
struct form { struct form *next; const char *action; u8 post; };
struct state { u8 bold, in, pre, head; u16 item; u8 code; };
struct line { u32 at; struct state s; };
struct place { u32 hash, at; };	/* where an id stands, for addresses with # */
static struct page {
	char *txt[NPAGE], *str; u32 n, nstr, npages, nl, title_n, main;
	struct item *items, *last; struct form *forms, *lastf; u16 nitem, nform;
	struct place *ids; u32 nids;
	struct line *rows[16]; u32 nrow, wide;	/* 512 lines in each */
	u8 full, html, latin, named;
	/* the reader */
	u8 st, space, pre, depth, bold, quote, amp, skip[9], started, any; u16 link, ntag; u32 ol[8]; u8 title_on, ncell, u8left, cell0, tdepth, tbad; u32 tab;	/* tab: where the table begins; tbad: its cells have lines of their own */ const char *sel;
	char tag[TAGLEN + 4], ent[12], title[100], url[URLLEN + 4], base[URLLEN + 4], type[40], note[100];
} *P;
char scratch[1920];
static int W = 80, H = 24, cur = -1, top, tty_, fd_ = -1, pid_; static struct termios was; static int past[16]; static int npast;
static void *get(u32 n) { long r = sys(NR_mmap2, 0, n, 3, 0x22, -1, 0); return BADPTR(r) ? NULL : (void *)r; }
static void *more(void)	/* a page of 4 KB, as long as others still find some, too */
{ u32 i[16] = { 0 }; return sys(NR_sysinfo, i) >= 0 && i[5] < 60000 ? NULL : get(4096); }
static void *more2(void) { void *p = more(); if (p) sys(NR_munmap, p, 4096), p = get(8192); return p; }
static u32 strcspn_(const char *s, const char *set) { u32 n = 0; while (s[n] && !strchr(set, s[n])) n++; return n; }
static int low(int c) { return c >= 'A' && c <= 'Z' ? c | 32 : c; }
static int same(const char *a, const char *b) { while (*a && low(*a) == low(*b)) a++, b++; return !*a && !*b; }
static int begins(const char *s, const char *w) { while (*w && low(*s) == *w) s++, w++; return !*w; }
static int among(const char *list, const char *w) { u32 n = strlen(w); const char *p = list; while ((p = strstr(p, w))) { if ((p == list || p[-1] == ' ') && (p[n] == ' ' || !p[n])) return 1; p++; } return 0; }	/* the list has small letters */
static void copy(char *d, const char *s, u32 max) { while (*s && --max) *d++ = *s++; *d = 0; }
/* ---- memory of a page ---- */
static char *keep(const char *s)	/* a text that lives as long as the page */
{
	u32 n = strlen(s) + 1; char *q; if (n > 2000) n = 2000;
	if (!P->str || P->nstr + n > 4096) { if (P->npages >= NPAGE || !(q = more())) { P->full = 1; return NULL; } P->npages++; *(char **)q = P->str; P->str = q; P->nstr = 4; }
	q = P->str + P->nstr; memcpy(q, s, n); q[n - 1] = 0; P->nstr += n; return q;
}
static void *room(u32 n) { char *q; P->nstr = (P->nstr + 3) & ~3u; if (!P->str || P->nstr + n > 4096) { if (!keep("")) return NULL; if (P->nstr + n + 4 > 4096) { P->nstr = 4096; if (!keep("")) return NULL; } P->nstr = (P->nstr + 3) & ~3u; } q = P->str + P->nstr; P->nstr += n; memset(q, 0, n); return q; }
static void add(int c)
{
	u32 k = P->n >> 12; if (P->full) return;
	if (k >= NPAGE || (!P->txt[k] && (P->npages >= NPAGE || !(P->txt[k] = more())))) { P->full = 1; return; }
	if (!(P->n & 4095)) P->npages++;
	P->txt[k][P->n++ & 4095] = c;
}
static u8 at(u32 i) { return i < P->n ? P->txt[i >> 12][i & 4095] : '\n'; }
static void drop(void)
{
	int i; char *q; if (!P) return; for (i = 0; i < NPAGE && P->txt[i]; i++) sys(NR_munmap, P->txt[i], 4096); while ((q = P->str)) P->str = *(char **)q, sys(NR_munmap, q, 4096);
	if (P->ids) sys(NR_munmap, P->ids, 8192);
	for (i = 0; i < 16 && P->rows[i]; i++) sys(NR_munmap, P->rows[i], 512 * sizeof(struct line)); sys(NR_munmap, P, sizeof *P); P = NULL;
}
static struct item *item(int n) { struct item *t = P->items; while (t && n--) t = t->next; return t; }
/* ---- addresses ---- */
static int scheme(const char *s) { const char *p = s; while ((*p | 32) >= 'a' && (*p | 32) <= 'z') p++; return *p == ':' && p > s; }
static void resolve(char *o, const char *base, const char *r)	/* what the address r in the page `base` means; o has URLLEN + 4 bytes */
{
	char *const end = o + URLLEN, *root, *p, *q; const char *s; while (*r == ' ') r++;
	if (scheme(r)) { copy(o, r, URLLEN); goto clean; }
	copy(o, base, URLLEN); if ((p = strchr(o, '#'))) *p = 0;
	if (r[0] == '#') { q = o + strlen(o); copy(q, r, end - q); goto clean; }
	if (!(root = strstr(o, "://"))) { if (r[0] == '/') { copy(o, r, URLLEN); return; } root = o; for (p = q = o; *p; p++) if (*p == '/') q = p + 1; copy(q, r, end - q); goto clean; }	/* a file */
	if (r[0] == '/' && r[1] == '/') { copy(root + 1, r, end - root - 1); goto clean; }
	root += 3; if (!(p = strchr(root, '/'))) { p = root; while (*p && *p != '?') p++; if (p + 2 < end) *p++ = '/', *p-- = 0; } root = p;
	if (!r[0]) return;
	if ((q = strchr(root, '?'))) *q = 0;
	if (r[0] == '?') { q = root + strlen(root); copy(q, r, end - q); goto clean; }
	if (r[0] == '/') { copy(root, r, end - root); } else { for (q = p = root; *p && *p != '?'; p++) if (*p == '/') q = p + 1; copy(q, r, end - q); }
	/* . and .. */
	for (p = q = root, s = root; *p; ) {
		if (*p == '?' || *p == '#') { while (*p) *q++ = *p++; break; }
		if (p[0] == '/' && p[1] == '.' && (p[2] == '/' || !p[2] || p[2] == '?')) { p += 2; if (*p != '/') *q++ = '/'; continue; }
		if (p[0] == '/' && p[1] == '.' && p[2] == '.' && (p[3] == '/' || !p[3] || p[3] == '?')) { p += 3; while (q > s && *--q != '/') ; if (*p != '/') *q++ = '/'; continue; }
		*q++ = *p++;
	}
	*q = 0;
clean:	for (p = q = o; *p; p++) if ((u8)*p > ' ' && *p != 127 && !((u8)*p == 0xc2 && (u8)p[1] < 0xa0)) *q++ = *p; else if (*p == ' ') *q++ = ' '; else if ((u8)*p == 0xc2 && p[1]) p++;	/* first what must not be there, then the blanks */
	*q = 0; for (p = o; (p = strchr(p, ' ')); p += 3) { u32 l = strlen(p + 1); if (p + l + 3 >= end) { *p = 0; break; } memmove(p + 3, p + 1, l + 1); memcpy(p, "%20", 3); } return;
}
/* ---- HTML to text ---- */
static void out(int c) { add(c); if (c != '\n') P->nl = 0; else { P->nl++; if (P->ncell) P->tbad = 1; } P->any = 1; P->cell0 = 0; }
static void block(u32 n) { P->space = 0; if (!P->any) return; while (P->nl < n && !P->full) out('\n'); }	/* the next text begins a new line; 2: after an empty one */
static void code2(int c, int n) { add(c); add(0x40 | (n >> 6 & 63)); add(0x40 | (n & 63)); }
static void mark(int c) { if (P->space && (c == ITEM || c == BOLD || c == CODE)) { if (!P->nl && P->any && !P->cell0) out(' '); P->space = 0; } add(c); }
static void ch(u32 c)	/* one character of the text, in Unicode */
{
	if (c == 9 && P->pre) { ch(' '); ch(' '); ch(' '); c = ' '; }
	if (c == 0xa0) c = P->pre ? ' ' : 0xa0;
	if (P->title_on) { u32 n = P->title_n; if (n < sizeof P->title - 5) { if (c <= ' ') { if (n && P->title[n - 1] != ' ') P->title[n++] = ' '; } else if (c < 128) P->title[n++] = c == 127 ? '?' : c; else if (c >= 0xa0 && c < 0x800) P->title[n++] = 192 | c >> 6, P->title[n++] = 128 | (c & 63); else if (c >= 0x800 && c < 0x10000) P->title[n++] = 224 | c >> 12, P->title[n++] = 128 | (c >> 6 & 63), P->title[n++] = 128 | (c & 63); P->title[n] = 0; P->title_n = n; } return; }
	if (P->pre == 2) { if (c != '\r') P->pre = 1; if (c == '\n') return; }	/* a new line right after <pre> does not count */
	if (P->pre && c == '\n') { P->space = 0; if (P->any) out('\n'); return; }
	if (c == ' ' || c == '\n' || c == '\r' || c == 9) { if (P->pre && c == ' ') out(' '); else P->space = 1; return; }
	if (c < 32 || (c >= 127 && c < 160) || c == 0xad || (c >= 0x200b && c <= 0x200f) || (c >= 0x2028 && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069) || c == 0xfeff || (c >= 0xd800 && c < 0xe000) || c > 0x10ffff) return;	/* commands to the terminal, and characters that turn the text round */
	if (P->space) { P->space = 0; if (P->any && !P->nl && !P->cell0) out(' '); }
	if (c == 0xa0) c = ' ';
	if (c < 128) out(c); else if (c < 0x800) out(192 | c >> 6), out(128 | (c & 63)); else if (c < 0x10000) out(224 | c >> 12), out(128 | (c >> 6 & 63)), out(128 | (c & 63)); else out(240 | c >> 18), out(128 | (c >> 12 & 63)), out(128 | (c >> 6 & 63)), out(128 | (c & 63));
}
static void str(const char *s)	/* a text in UTF-8 */
{ while (*s) { u32 c = (u8)*s++; int n = c < 0xc0 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3; if (n) for (c &= 63 >> n; n && (*s & 0xc0) == 0x80; n--) c = c << 6 | (*s++ & 63); ch(c); } }
static u32 entity(const char *e)	/* what stands between & and ; -- 0: unknown */
{
	static const char names[] = "amp\0&\0lt\0<\0gt\0>\0quot\0\"\0apos\0'\0nbsp\0\xa0\0copy\0\xa9\0reg\0\xae\0laquo\0\xab\0raquo\0\xbb\0middot\0\xb7\0deg\0\xb0\0euro\0\1\0hellip\0\2\0mdash\0\3\0ndash\0\4\0lsquo\0\5\0rsquo\0\6\0ldquo\0\7\0rdquo\0\x8\0bull\0\x9\0"
		"rarr\0\xa\0larr\0\xb\0trade\0\xc\0minus\0\xd\0times\0\xd7\0szlig\0\xdf\0aring\0\xe5\0oslash\0\xf8\0aelig\0\xe6\0ntilde\0\xf1\0ccedil\0\xe7\0sect\0\xa7\0para\0\xb6\0pound\0\xa3\0plusmn\0\xb1\0frac12\0\xbd\0sup2\0\xb2\0iexcl\0\xa1\0iquest\0\xbf\0shy\0\xad\0";
	static const u16 far_[] = { 0, 0x20ac, 0x2026, 0x2014, 0x2013, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2192, 0x2190, 0x2122, 0x2212 }; const char *p; u32 c = 0;
	if (*e == '#') { e++; if ((*e | 32) == 'x') { for (e++; *e; e++) { int d = *e >= '0' && *e <= '9' ? *e - '0' : (*e | 32) >= 'a' && (*e | 32) <= 'f' ? (*e | 32) - 87 : -1; if (d < 0) return 0; c = c << 4 | d; } } else for (; *e; e++) { if (*e < '0' || *e > '9') return 0; c = c * 10 + *e - '0'; }
		if (c >= 128 && c < 160) { static const u16 w[32] = { 0x20ac, 0, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17d, 0, 0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, 0, 0x17e, 0x178 }; c = w[c - 128]; } return c ? c : 0xfffd; }
	for (p = names; *p; p += strlen(p) + 1, p += strlen(p) + 1) if (!strcmp(p, e)) { c = (u8)p[strlen(p) + 1]; return c < 14 ? far_[c] : c; }
	{ static const char gr[] = "alpha\0beta\0gamma\0delta\0epsilon\0zeta\0eta\0theta\0iota\0kappa\0lambda\0mu\0nu\0xi\0omicron\0pi\0rho\0sigmaf\0sigma\0tau\0upsilon\0phi\0chi\0psi\0omega\0", more_[] = "uarr\0darr\0harr\0le\0ge\0ne\0asymp\0infin\0sum\0radic\0part\0check\0hearts\0sbquo\0bdquo\0lsaquo\0rsaquo\0dagger\0permil\0prime\0frac14\0frac34\0sup1\0sup3\0micro\0cent\0yen\0divide\0not\0scaron\0Scaron\0thinsp\0ensp\0emsp\0oelig\0OElig\0Oslash\0Aring\0AElig\0Ntilde\0Ccedil\0eth\0thorn\0yacute\0ordm\0ordf\0";
	  static const u16 v[] = { 0x2191, 0x2193, 0x2194, 0x2264, 0x2265, 0x2260, 0x2248, 0x221e, 0x2211, 0x221a, 0x2202, 0x2713, 0x2665, 0x201a, 0x201e, 0x2039, 0x203a, 0x2020, 0x2030, 0x2032, 0xbc, 0xbe, 0xb9, 0xb3, 0xb5, 0xa2, 0xa5, 0xf7, 0xac, 0x161, 0x160, 32, 32, 32, 0x153, 0x152, 0xd8, 0xc5, 0xc6, 0xd1, 0xc7, 0xf0, 0xfe, 0xfd, 0xba, 0xaa }; u32 k = 0;
	  for (p = gr; *p; p += strlen(p) + 1, k++) if ((e[0] | 32) == p[0] && !strcmp(p + 1, e + 1)) return 0x3b1 + k - (e[0] < 'a' ? 32 : 0); for (p = more_, k = 0; *p; p += strlen(p) + 1, k++) if (!strcmp(p, e)) return v[k]; }
	{ static const char acc[] = "grave\0acute\0circ\0tilde\0uml\0"; static const char base[] = "aeiouAEIOU"; static const u8 first[] = { 0xe0, 0xe8, 0xec, 0xf2, 0xf9, 0xc0, 0xc8, 0xcc, 0xd2, 0xd9 }; const char *b = strchr(base, e[0]); int k = 0;	/* letters with an accent */
	  if (b && e[0]) for (p = acc; *p; p += strlen(p) + 1, k++) if (!strcmp(p, e + 1)) { int l = (b - base) % 5; if (k == 3) return l == 0 || l == 3 ? first[b - base] + 3 : 0; if (k == 4) return first[b - base] + (l == 0 || l == 3 ? 4 : 3); return first[b - base] + k; } }
	return 0;
}
static const char *attr(const char *name, char *o, u32 max)	/* the value of an attribute of the tag, NULL without it; at most max - 5 bytes of it */
{
	char *p = P->tag; char q, *s, *e, n[24]; u32 k; while (*p && *p != ' ') p++;
	for (;;) {
		while (*p == ' ' || *p == '/') p++; if (!*p) return NULL;
		for (k = 0; *p && *p != '=' && *p != ' ' && *p != '/'; p++) if (k < 23) n[k++] = low(*p); n[k] = 0; if (*p == '=' && !k) { p++; continue; }
		while (*p == ' ') p++; s = e = p;
		if (*p == '=') { p++; while (*p == ' ') p++; if (*p == '"' || *p == '\'') { q = *p++; s = p; while (*p && *p != q) p++; e = p; if (*p) p++; } else { s = p; while (*p && *p != ' ') p++; e = p; } }
		if (strcmp(n, name)) continue;
		for (k = 0; s < e && k < max - 5; ) {
			if (*s == '&') { char b[12]; u32 i = 0, c; while (i < 10 && s + 1 + i < e && s[1 + i] != ';' && s[1 + i] != '&' && s[1 + i] != '=') b[i] = s[1 + i], i++; b[i] = 0; if (s + 1 + i < e && s[1 + i] == ';' && (c = entity(b))) { s += i + 2; if (c < 32 || (c >= 127 && c < 160)) continue; if (c < 128) o[k++] = c; else if (c < 0x800) o[k++] = 192 | c >> 6, o[k++] = 128 | (c & 63); else o[k++] = 224 | c >> 12, o[k++] = 128 | (c >> 6 & 63), o[k++] = 128 | (c & 63); continue; } }
			if ((u8)*s < 32 || *s == 127) { s++; continue; } if ((u8)*s == 0xc2 && s + 1 < e && (u8)s[1] < 0xa0) { s += 2; continue; }	/* commands to the terminal */
			o[k++] = *s++;
		}
		o[k] = 0; return o;
	}
}
static struct item *fresh(int kind, const char *a, const char *b)
{
	struct item *t; if (P->nitem >= 4000 || !(t = room(sizeof *t))) return NULL; t->kind = kind; t->form = P->nform; t->a = keep(a); t->b = b ? keep(b) : ""; if (!t->a || !t->b) return NULL; t->at = P->n;
	if (P->last) P->last->next = t; else P->items = t; P->last = t; P->nitem++; return t;
}
static void unlink_(void) { if (P->link) mark(OFF), P->link = 0; }
static void field(int kind, const char *n, const char *v, int on)
{ struct item *t; if (kind != 'h' && P->space) { P->space = 0; if (P->any && !P->nl && !P->cell0) out(' '); } if (!(t = fresh(kind, n, v))) return; t->on = on; if (kind == 'h') return; code2(FIELD, P->nitem - 1); P->nl = P->cell0 = 0; P->any = 1; P->space = 1; }
static u32 hash(const char *s) { u32 h = 5381; while (*s) h = h * 33 + (u8)*s++; return h; }
static void cell(void)	/* the next column of a row */
{ char v[12]; u32 n = P->ncell++; if (n) { P->space = 0; if (P->bold) P->bold = 0; add(COL); add(0x40 + (n > 60 ? 60 : n)); add(0x40); P->nl = 0; P->cell0 = 1; } if (attr("colspan", v, 12) && (n = num(v, NULL)) > 1 && n < 60) P->ncell += n - 1; if (P->ncell > 100) P->ncell = 100; }
static int field_wide(struct item *t); static struct item *item(int n); static u32 letter(u32 *i); static int wide(u32 c); static void redo(u32 from);
static int marker(u32 j) { int n = ((at(j) & 63) << 6 | (at(j + 1) & 63)) + 1; return n < 10 ? 3 : n < 100 ? 4 : n < 1000 ? 5 : 6; }	/* [12] in front of a link, in the text of -d */
static void columns(u32 i)	/* a table is complete: how wide its columns are, and where each of them begins */
{
	u8 w[62] = { 0 }; int k = 0, x = 0, n = 0, m, cap, sum; u32 c, j, from = i; if (P->tbad) return;
	for (j = i; ; ) { if (j < P->n) c = letter(&j); else c = '\n'; if (c == COL || c == '\n') { int next = c == COL ? at(j) - 0x40 : 0; if (x > 120) x = 120; if ((c == '\n' || next == k + 1) && x > w[k]) w[k] = x; if (k > n) n = k; x = 0; k = next; if (c == COL) j += 2; else if (j >= P->n) break; continue; }
		if (c == ITEM) x += tty_ ? 0 : marker(j), j += 2; else if (c == FIELD) x += field_wide(item((at(j) & 63) << 6 | (at(j + 1) & 63))), j += 2; else if (c == IN) j++; else if (c >= 32) x += wide(c); }
	if (!n) return; for (cap = 120; cap > 5; cap--) { for (sum = 0, m = 0; m <= n; m++) sum += (w[m] < cap ? w[m] : cap) + 3; if (sum <= W + 2) break; } if (sum > W + 2 || sum > 190) return;	/* the widest give way first */
	for (j = i; j < P->n; ) { u32 a = j; c = letter(&j); if (c == COL) { for (x = 0, m = 0; m < at(a + 1) - 0x40; m++) x += (w[m] < cap ? w[m] : cap) + 3; a += 2; P->txt[a >> 12][a & 4095] = 0x40 + x - 2; j += 2; } else if (c == ITEM || c == FIELD) j += 2; else if (c == IN) j++; }
	redo(from);
}
static void indent(void) { add(IN); add(0x40 + (P->depth > 6 ? 6 : P->depth) * 2 + P->quote * 2); }
static void tag(void)
{
	char *t = P->tag, n[12], *const v = scratch, *const w = scratch + 600; int end = 0, i; u32 k; const char *q;
	for (i = 0; t[i]; i++) if (t[i] == '\n' || t[i] == '\r' || t[i] == 9) t[i] = ' ';
	if (*t == '/') end = 1, t++; for (k = 0; t[k] && t[k] != ' ' && t[k] != '/' && k < 11; k++) n[k] = low(t[k]); n[k] = 0; if (!k) return;
	if (!end && (attr("id", v, 200) || (n[0] == 'a' && !n[1] && attr("name", v, 200))) && (P->ids || (P->ids = more2()))) { if (P->nids < 1024) P->ids[P->nids].hash = hash(v), P->ids[P->nids++].at = P->n; }
	if (!end && among("script style template svg math iframe object audio video canvas noembed", n)) { if (P->ntag && P->tag[P->ntag - 1] == '/' && (n[0] == 's' || n[0] == 'm')) return; copy((char *)P->skip, n, 9); P->st = 3; P->amp = 0; return; }
	if (!end && !P->main && (!strcmp(n, "main") || (attr("role", v, 8) && same(v, "main")))) P->main = P->n;	/* where the page itself begins, behind its menus */
	if (!strcmp(n, "title")) { P->title_on = !end && !P->title_n; return; }
	if (!strcmp(n, "body")) { P->title_on = 0; return; }
	if (!strcmp(n, "base")) { if (attr("href", v, URLLEN)) { resolve(w, P->url, v); copy(P->base, w, URLLEN); } return; }
	if (!strcmp(n, "meta")) { if ((q = attr("charset", v, 40)) || ((q = attr("content", v, 100)) && (q = strstr(v, "charset=")) && (q += 8))) P->latin = begins(q, "iso-8859") || begins(q, "windows-125") || begins(q, "latin1"); return; }
	if (!strcmp(n, "br")) { P->space = 0; if (P->any) out('\n'); return; }
	if (!strcmp(n, "hr")) { block(1); add(RULE); P->nl = 0; P->any = 1; block(1); return; }
	if (!strcmp(n, "a")) {
		unlink_(); if (end || !attr("href", v, URLLEN) || begins(v, "javascript:")) return;
		resolve(w, P->base, v); if (P->space && P->any && !P->nl && !P->cell0) out(' '); P->space = 0; if (!fresh('a', w, NULL)) return; code2(ITEM, P->nitem - 1); P->link = 1; return;
	}
	if (among("b strong th", n)) { if (n[0] == 't' && !end) cell(); mark(end ? THIN : BOLD); return; }
	if (among("code kbd samp tt var", n)) { if (!P->pre) mark(end ? PROSE : CODE); return; } if (!strcmp(n, "q")) { ch(end ? 0x201d : 0x201c); return; }
	if (!strcmp(n, "td")) { if (!end) cell(); return; }
	if (!strcmp(n, "tr")) { P->ncell = 0; block(1); mark(THIN); indent(); return; }
	if (!strcmp(n, "table")) { if (end) { P->ncell = 0; if (P->tdepth) P->tdepth--; if (!P->tdepth) columns(P->tab); block(2); } else { if (P->tdepth++) P->tbad = 1; else { P->ncell = 0; block(P->depth ? 1 : 2); P->tbad = 0; P->tab = P->n; } if (P->tdepth > 200) P->tdepth = 200; } mark(THIN); indent(); return; }
	if (n[0] == 'h' && n[1] >= '1' && n[1] <= '6' && !n[2]) { if (end) mark(PLAIN); block(2); if (!end) mark(n[1] < '3' ? HEAD : HEAD3); return; }
	if (!strcmp(n, "p") || !strcmp(n, "dl") || !strcmp(n, "figure") || !strcmp(n, "fieldset")) { block(P->depth ? 1 : 2); return; }
	if (!strcmp(n, "ul") || !strcmp(n, "ol") || !strcmp(n, "menu")) {
		if (end) { if (P->depth) P->depth--; block(P->depth ? 1 : 2); indent(); } else { block(P->depth ? 1 : 2); if (P->depth < 200) P->depth++; if (P->depth <= 8) { P->ol[P->depth - 1] = n[0] == 'o'; if (n[0] == 'o' && attr("start", v, 12)) P->ol[P->depth - 1] = num(v, NULL); } } return;
	}
	if (!strcmp(n, "li")) { block(1); if (end) return; k = P->depth && P->depth <= 8 ? P->ol[P->depth - 1] : 0; i = P->depth; P->depth = i ? i - 1 : 0; indent(); P->depth = i; if (k) { char b[12], *p = b + 11; u32 x = P->ol[P->depth - 1]++; if (!P->ol[P->depth - 1]) P->ol[P->depth - 1] = 1; *p = 0; *--p = '.'; do *--p = '0' + x % 10; while (x /= 10); str(p); } else ch(P->depth < 2 ? 0x2022 : P->depth == 2 ? 0x25e6 : 0x25aa); out(' '); P->space = 0; indent(); P->nl = 0; return; }
	if (!strcmp(n, "dt")) { block(1); mark(end ? THIN : BOLD); return; }
	if (!strcmp(n, "dd")) { mark(THIN); block(1); if (!end) { P->quote++; indent(); P->quote--; } else indent(); return; }
	if (!strcmp(n, "blockquote")) { block(2); if (end) { if (P->quote) P->quote--; } else if (P->quote < 5) P->quote++; indent(); return; }
	if (!strcmp(n, "pre") || !strcmp(n, "textarea")) { if (n[0] == 't') { if (!end) { attr("name", w, 100) ? 0 : (w[0] = 0); field('t', w, "", 0); copy((char *)P->skip, n, 9); P->st = 3; P->amp = 0; } return; } block(2); mark(end ? FLOW : PRE); P->pre = end ? 0 : 2; return; }
	if (!strcmp(n, "img")) {	/* a picture can be looked at like a link is followed; the little ones are decoration */
		int in = P->link, old = P->nitem - 1; u32 px = attr("width", v, 12) ? num(v, NULL) : 999, l; if (in) for (l = P->nitem; l && item(l - 1)->kind != 'a'; l--) old = l - 2;
		if (px < 40 || !attr("src", v, URLLEN) || begins(v, "data:")) w[0] = 0; else resolve(w, P->base, v); if ((q = strchr(w, '?')) && strstr(w, "://")) l = q - w; else l = strlen(w); if (l > 4 && begins(w + l - 4, ".svg")) w[0] = 0;
		if (!attr("alt", v, 200)) v[0] = 0; if (!w[0] || !fresh('i', w, NULL)) { if (v[0]) { ch('['); str(v); ch(']'); } return; }
		if (P->space && P->any && !P->nl && !P->cell0) out(' '); P->space = 0; code2(ITEM, P->nitem - 1); ch(0x25a3); ch(' '); str(v[0] ? v : "picture"); if (in) code2(ITEM, old); else mark(OFF); return;
	}
	if (!strcmp(n, "form")) {
		block(1); if (end) return; struct form *f = P->nform < 250 ? room(sizeof *f) : NULL; if (!f) return; resolve(w, P->base, attr("action", v, URLLEN) ? v : ""); if (!v[0] || !attr("action", v, URLLEN)) copy(w, P->url, URLLEN);
		f->action = keep(w); f->post = attr("method", v, 10) && low(v[0]) == 'p'; if (P->lastf) P->lastf->next = f; else P->forms = f; P->lastf = f; P->nform++; return;
	}
	if (!strcmp(n, "input")) {
		if (!attr("name", w, 100)) w[0] = 0; if (!attr("type", w + 120, 18)) copy(w + 120, "text", 12); if (!attr("value", v, 400)) v[0] = 0; q = w + 120;
		if (same(q, "hidden")) field('h', w, v, 0); else if (same(q, "submit") || same(q, "image")) field('s', w, v[0] ? v : "Send", 0); else if (same(q, "checkbox") || same(q, "radio")) { i = !!attr("checked", w + 140, 8); field(low(*q) == 'c' ? 'c' : 'r', w, v[0] ? v : "on", i); }
		else if (same(q, "password")) field('p', w, v, 0); else if (!same(q, "button") && !same(q, "reset") && !same(q, "file") && !same(q, "range") && !same(q, "color")) field('t', w, v, 0); return;
	}
	if (!strcmp(n, "button")) { if (!end && (!attr("type", v, 12) || same(v, "submit"))) { if (!attr("name", w, 100)) w[0] = 0; if (!attr("value", v, 100)) v[0] = 0; field('s', w, v[0] ? v : "Send", 0); } return; }
	if (!strcmp(n, "select")) { if (end) { P->sel = NULL; return; } P->sel = keep(attr("name", w, 100) ? w : ""); return; }
	if (!strcmp(n, "option")) { if (end) { P->space = 1; return; } if (P->sel) { i = !!attr("selected", w, 8); if (!attr("value", v, 200)) v[0] = 0; P->space = 1; field('r', P->sel, v, i); } return; }	/* each choice is a round button */
	if (among("div section article header footer main nav aside address details summary figcaption center legend caption", n)) { block(1); return; }
}
static void flush_ent(void) { char *e = P->ent; P->ent[P->amp - 1] = 0; P->amp = 0; ch('&'); while (*e) ch((u8)*e++); }
static void feed(u8 c)	/* the next byte of the page */
{
	static u32 uc; u32 u;
	switch (P->st) {
	case 0:
		if (P->html && c == '<') { if (P->amp) flush_ent(); P->st = 1; P->ntag = 0; return; }
		if (P->amp) { if (c == ';') { P->ent[P->amp - 1] = 0; if ((u = entity(P->ent))) { P->amp = 0; ch(u); return; } flush_ent(); ch(';'); return; } if (P->amp < 11 && (c == '#' || (c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z'))) { P->ent[P->amp++ - 1] = c; return; } flush_ent(); }
		if (P->html && c == '&') { P->amp = 1; return; }
		if (c < 128) { P->u8left = 0; ch(c); } else if (P->latin) { char b[8] = "#"; u32 k = c, i = 4; b[4] = 0; while (i > 1) b[--i] = '0' + k % 10, k /= 10; ch(entity(b)); }
		else if (c >= 0xc0) P->u8left = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3, uc = c & (63 >> P->u8left); else if (P->u8left) { uc = uc << 6 | (c & 63); if (!--P->u8left) ch(uc); } return;
	case 1:
		if (!P->ntag && !(c == '!' || c == '/' || c == '?' || ((c | 32) >= 'a' && (c | 32) <= 'z'))) { P->st = 0; ch('<'); feed(c); return; }
		if (c == '>') { char q = 0; u32 i; if (P->tag[0] != '!' ) for (i = 0; i < P->ntag; i++) { char x = P->tag[i]; if (q) { if (x == q) q = 0; } else if ((x == '"' || x == '\'') && i && (P->tag[i - 1] == '=' || P->tag[i - 1] == ' ')) q = x; } if (q && P->ntag < TAGLEN) { P->tag[P->ntag++] = c; return; }	/* it stands in quotes */
			P->tag[P->ntag] = 0; P->st = 0; if (P->tag[0] != '!' && P->tag[0] != '?') tag(); return; }
		if (P->ntag < TAGLEN) P->tag[P->ntag++] = c; if (P->ntag == 3 && !strncmp(P->tag, "!--", 3)) P->st = 2, P->amp = 0; return;
	case 2: if (c == '-') { if (P->amp < 2) P->amp++; } else { if (c == '>' && P->amp == 2) P->st = 0; P->amp = 0; } return;	/* a comment */
	case 3:	/* until </NAME: amp counts what has been seen of it */
		if (P->amp == 0) { P->amp = c == '<'; return; } if (P->amp == 1) { P->amp = c == '/' ? 2 : c == '<'; return; }
		if (low(c) == P->skip[P->amp - 2]) { if (!P->skip[++P->amp - 2]) P->st = 4; return; } P->amp = c == '<'; return;
	case 4: if (c == '>') P->st = 0, P->amp = 0; return;
	}
}
/* ---- lines ---- */
static int wide(u32 c) { return (c >= 0x300 && c < 0x370) || (c >= 0xfe00 && c <= 0xfe0f) ? 0 : (c >= 0x1100 && c < 0x1160) || (c >= 0x2e80 && c < 0xa4d0) || (c >= 0xac00 && c < 0xd7a4) || (c >= 0xf900 && c < 0xfb00) || (c >= 0xff00 && c < 0xff61) || (c >= 0x1f300 && c < 0x1fb00) ? 2 : 1; }
static u32 letter(u32 *i) { u32 c = at(*i), n; if (c < 0xc0) { ++*i; return c; } n = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3; c &= 63 >> n; for (++*i; n && (at(*i) & 0xc0) == 0x80; n--) c = c << 6 | (at((*i)++) & 63); return c; }
static u32 cut(const char *s, u32 n) { u32 i = 0; while (s[i] && n) { i++; while ((s[i] & 0xc0) == 0x80) i++; n--; } return i; }
static u32 chars(const char *s) { u32 n = 0; for (; *s; s++) n += (*s & 0xc0) != 0x80; return n; }
#define TEXTW 26
static int field_wide(struct item *t) { int w = !t ? 0 : t->kind == 't' || t->kind == 'p' ? TEXTW + 2 : t->kind == 's' ? (int)chars(t->b) + 4 : 3; return w > W - 4 ? W - 4 : w; }
#define TEXT_MAX 96			/* longer lines are hard to read */
static int style(struct state *s, int c) { if (c == OFF) s->item = 0; else if (c == BOLD || c == THIN) s->bold = c == BOLD; else if (c == PRE || c == FLOW) s->pre = c == PRE; else if (c == HEAD || c == HEAD3 || c == PLAIN) s->head = c == HEAD ? 1 : c == HEAD3 ? 2 : 0; else if (c == CODE || c == PROSE) s->code = c == CODE; else return 0; return 1; }
static int column(int x, int stop) { return stop <= 0 || stop > W - 6 ? x + 3 : (x < stop ? stop : x + 1) + 2; }	/* where the text of the cell begins */
static void colour(struct state *s, int number) { ps("\033[0"); if (s->bold || s->head) ps(";1"); if (s->head || s->code) ps(s->head == 1 ? ";38;5;204" : s->head ? ";38;5;214" : ";38;5;114"); if (number >= 0) ps(number == cur ? ";7" : ";4;38;5;75"); pc('m'); }
static void show_field(struct item *t, int n, struct state *s)
{
	int w = field_wide(t), k, i; if (!t) return; ps(n == cur ? "\033[0;7m" : "\033[0;48;5;238;38;5;255m");
	if (t->kind == 'c' || t->kind == 'r') { pc(t->kind == 'c' ? '[' : '('); pc(t->on ? t->kind == 'c' ? 'x' : '*' : ' '); pc(t->kind == 'c' ? ']' : ')'); }
	else { const char *v = t->b; k = chars(v); if (t->kind == 's') { ps("  "); w -= 4; } else { pc(' '); w -= 2; if (k > w) v += cut(v, k - w), k = w; } if (t->kind == 'p') for (i = 0; i < k; i++) pc('*'); else for (i = cut(v, w); i-- && *v; v++) pc((u8)*v < 32 || *v == 127 ? '?' : *v); for (; k < w; k++) pc(' '); ps(t->kind == 's' ? "  " : " "); }
	colour(s, s->item ? s->item - 1 : -1);
}
static u32 prep(u32 i, struct state *s)	/* what is at the beginning of a line and takes no room; it also sets the indentation of this line */
{
	for (; i < P->n; i++) { int c = at(i); if (c == IN) s->in = at(++i) - 0x40; else if (c < 32 && style(s, c)) ; else if (c != ' ' || s->pre) break; }
	return i;
}
/* One line of the screen from i on: returns where the next one begins, and changes s to what holds there.
 * draw: prints it. hit: a column; its link comes back in *who. */
static u32 line(u32 i, struct state *s, int draw, int hit, int *who)
{
	struct state t, b; int glue = 0; u32 j, end = 0, brk = 0, c; int x, k, w, R; i = j = prep(i, s); t = b = *s; x = s->in; if (x > W / 2) x = W / 2; R = W > TEXT_MAX && !s->pre ? TEXT_MAX : W;
	for (; ; ) {
		u32 a = j; if (j >= P->n) { end = P->n; break; } c = letter(&j);
		if (c == '\n') { end = j; break; }
		if (c == ITEM) { t.item = ((at(j) & 63) << 6 | (at(j + 1) & 63)) + 1; j += 2; continue; }
		if (c == FIELD) { w = field_wide(item((at(j) & 63) << 6 | (at(j + 1) & 63))); j += 2; if (x + w > R && x > s->in) { end = a; break; } x += w; glue = w == 3; if (!glue) brk = j, b = t; continue; }	/* a small button stays with its name */
		if (c == IN) { t.in = at(j++) - 0x40; continue; } if (c == RULE) { x = R; continue; }
		if (c == COL) { R = W; x = column(x, at(j + 1) - 0x40); j += 2; if (x + 3 > W) { end = j; break; } t.in = x > W / 2 ? 0 : x; brk = j; b = t; continue; }
		if (c < 32) { style(&t, c); continue; }
		w = wide(c); if (x + w > R) { if (c == ' ' && !t.pre) { end = j; break; } if (brk && !t.pre) end = brk, t = b; else end = a; break; }
		x += w; if ((c == ' ' && !glue) || c == '-') brk = j, b = t; glue = 0;
	}
	if (draw || who) {
		struct state d = *s; x = s->in > W / 2 ? W / 2 : s->in; if (draw) { for (k = 0; k < x; k++) pc(' '); colour(&d, d.item ? d.item - 1 : -1); }
		for (j = i; j < end; ) {
			u32 a = j; c = letter(&j); if (c == '\n') break;
			if (c == ITEM) { d.item = ((at(j) & 63) << 6 | (at(j + 1) & 63)) + 1; j += 2; if (draw) colour(&d, d.item - 1); continue; }
			if (c == FIELD) { int n = (at(j) & 63) << 6 | (at(j + 1) & 63); struct item *f = item(n); j += 2; w = field_wide(f); if (who && hit >= x && hit < x + w) *who = n; if (draw) show_field(f, n, &d); x += w; continue; }
			if (c == IN) { d.in = at(j++) - 0x40; continue; } if (c == COL) { k = column(x, at(j + 1) - 0x40); j += 2; if (k + 3 > W) break; if (draw) { ps("\033[0;38;5;240m"); for (; x < k - 2; x++) pc(' '); ps("\xe2\x94\x82 "); colour(&d, d.item ? d.item - 1 : -1); } x = k; continue; } if (c == RULE) { if (draw) for (; x < R; x++) ps("\xe2\x94\x80"); continue; }
			if (c < 32) { style(&d, c); if (draw) colour(&d, d.item ? d.item - 1 : -1); continue; }
			w = wide(c); if (who && d.item && hit >= x && hit < x + w) *who = d.item - 1; x += w; if (draw) for (; a < j; a++) pc(at(a));
		}
		if (draw) ps("\033[0m");
	}
	*s = t; return end;
}
#define ROW(i) (P->rows[(i) >> 9] + ((i) & 511))
static void rows(int all)	/* where the lines begin, for this width; all: the last one, too, which may still grow */
{
	struct state s; u32 i, e; if (P->wide != (u32)W) P->wide = W, P->nrow = 0;
	if (P->nrow) i = ROW(P->nrow - 1)->at, s = ROW(P->nrow - 1)->s, P->nrow--; else i = 0, memset(&s, 0, sizeof s);
	while (i < P->n && P->nrow < 16 * 512 - 1) {
		struct line l; l.at = i; l.s = s; e = line(i, &s, 0, 0, NULL); if (!all && e >= P->n) break;
		if (!P->rows[P->nrow >> 9] && !(P->rows[P->nrow >> 9] = get(512 * sizeof(struct line)))) { P->full = 1; break; }
		*ROW(P->nrow) = l; P->nrow++; if (e <= i) e = i + 1; i = e;
	}
}
static void redo(u32 from) { while (P->nrow && ROW(P->nrow - 1)->at > from) P->nrow--; }	/* the text from there on has changed */
static int row_of(u32 at) { int a = 0, b = P->nrow - 1; while (a < b) { int m = (a + b + 1) / 2; if (ROW(m)->at <= at) a = m; else b = m - 1; } return a; }
/* ---- fetching ---- */
static void hang(void) { int st; if (fd_ >= 0) sys(NR_close, fd_), fd_ = -1; if (pid_ > 0) sys(NR_kill, pid_, 15), sys(NR_wait4, pid_, &st, 0, 0); pid_ = 0; }
static int fetch(const char *url, const char *post)	/* begins; the answer comes through fd_ */
{
	const char *a[8]; char path[120]; int p[2], n = 0; volatile long err = 0;
	a[n++] = "curl"; a[n++] = "-sSi"; if (post) a[n++] = "-d", a[n++] = post; a[n++] = url; a[n] = NULL; whereis("curl", path);
	if (sys(NR_pipe2, p, 02000000) < 0) return -1;
	if (!(pid_ = vfork())) { int z = sys(NR_open, "/dev/null", 0, 0); if (z >= 0) sys(NR_dup2, z, 0); sys(NR_dup2, p[1], 1); sys(NR_dup2, p[1], 2); err = sys(NR_execve, path, a, environ); sys(NR_exit, 127); }
	sys(NR_close, p[1]); fd_ = p[0]; if (pid_ < 0 || err) { hang(); return -1; } return 0;
}
static void safe(const char *s, u32 most)	/* prints a text from outside, without what a terminal takes for a command */
{ for (; *s && most; s++) { u8 c = *s; if (c < 32 || c == 127) { pc('?'); most--; } else if (c == 0xc2 && (u8)s[1] < 0xa0) { pc('?'); most--; if (s[1]) s++; } else { pc(c); if ((s[1] & 0xc0) != 0x80) most--; } } }
static void bottom(const char *s) { if (!tty_) return; pf("\033[%u;1H\033[0;48;5;236;38;5;252m ", H); safe(s, W - 2); ps("\033[K\033[0m"); flush(); }
static int draw(void);
static int key(int ms_);
static void begin(const char *url) { drop(); if (!(P = get(sizeof *P))) { P = NULL; return; } copy(P->url, url, URLLEN); copy(P->base, url, URLLEN); P->html = 1; cur = -1; top = 0; }
static const char start[] = "<title>WebLyne</title><h1>WebLyne</h1><p>A small browser for the terminal: text, links and forms, without JavaScript.<p><b>g</b> asks for an address or for words to look up in Wikipedia, <b>Tab</b> goes from link to link, <b>Enter</b> follows, <b>b</b> goes back, <b>m</b> keeps a page in this list, <b>h</b> tells the rest."
	"<form action=https://wiby.me/><p>Search small, simple pages with Wiby: <input name=q> <input type=submit value=Search></form><form action=https://commons.wikimedia.org/w/index.php><p>Look for pictures in Wikimedia Commons: <input name=search> <input type=hidden name=ns6 value=1><input type=hidden name=title value=Special:Search><input type=submit value=Pictures><br>Then Tab to one with \342\226\243, and Enter shows it.</form><h2>Pages</h2><ul><li><a href=https://en.wikipedia.org/wiki/Main_Page>Wikipedia</a><li><a href=https://text.npr.org/>NPR, news as text</a><li><a href=https://www.kernel.org/>The Linux kernel</a><li><a href=https://andrei-staicu.github.io/picolinux/>PicoLinux</a>";
static const char help[] = "<title>Help</title><h1>Keys</h1><pre>arrows, j k      a line up or down      PgUp PgDn space  a page\nHome End         the beginning, the end\nTab, Shift-Tab   the next or last link, picture or field; n p do the same\nEnter, right     follows a link, shows a picture, changes a field, presses a button\nb, left          back\ng                an address, or words to look up in Wikipedia\n/ and .          finds a text, finds it again\n] and [          the next heading, the one before\nr                loads the page again\nd                saves what the link leads to, into this directory\nm                keeps this page in the list of the start page, or takes it out again\n~                the start page\nq                quits; Esc stops a page that is loading</pre><p>The mouse works, too: a click follows a link, the wheel moves the page.<p>There are no cookies, so pages that want a login do not work. Only TLS 1.3 is spoken.";
#define MARKS "/root/.bookmarks"
static void inside(const char *s) { while (*s && !P->full) feed(*s++); }
static void marks(void) { int fd = sys(NR_open, MARKS, 0, 0); char c; if (fd < 0) return; while (sys(NR_read, fd, &c, 1) == 1) feed(c); sys(NR_close, fd); }
/* A long head: only the lines that matter stay, and of one that has not ended yet, its beginning. */
static long shorter(char *b, long n)
{
	char *in = strchr(b, '\n'), *out, *end = b + n, *e; long k; if (!in) return n;
	for (out = ++in; in < end; in += k) {
		e = strchr(in, '\n'); k = e ? e + 1 - in : end - in;
		if (begins(in, "location:") || begins(in, "content-type:") || (!e && k < 14)) memmove(out, in, k), out += k;
		else if (!e) { *out++ = 'x'; if (in[k - 1] == '\r') *out++ = '\r'; }
	}
	*out = 0; return out - b;
}
/* Loads a page and shows it as it grows. 0, or -1 when there is nothing to see */
static int seek(const char *s, u32 from);
static int load_page(const char *want, const char *post)
{
	static char url[URLLEN + 4]; char *b = scratch, *h, *e, *p; int hops = 0, state = 0, code = 0, painted; long r, n, i; u32 total; struct { int fd; short ev, re; } w[2];
	copy(url, want, URLLEN);
again:	begin(url); if (!P) { bad("not enough memory"); return -1; }
	if (!strcmp(url, "about:start")) { inside(start); marks(); goto done; } if (!strcmp(url, "about:help")) { inside(help); goto done; }
	if (!begins(url, "http://") && !begins(url, "https://")) {
		if (scheme(url)) { copy(P->title, "This kind of address is not known here", 80); inside("<p>WebLyne knows http, https and files. The address was: "); str(url); goto done; }
		if ((p = strchr(url, '#'))) *p = 0;
		fd_ = url[0] == '-' && !url[1] ? 0 : sys(NR_open, url, 0, 0); if (fd_ < 0) { copy(P->title, "No such file", 80); inside("<p>There is no file "); str(url); goto done; }
		n = strlen(url); P->html = !(n > 4 && (same(url + n - 4, ".txt") || same(url + n - 3, ".md") || same(url + n - 5, ".lyne") || same(url + n - 2, ".c") || same(url + n - 3, ".sh") || same(url + n - 5, ".json") || same(url + n - 4, ".csv"))); state = 1;
	} else { char m[90] = "Connecting to "; copy(m + 14, url, 70); bottom(m); if (fetch(url, post)) { inside("<p>curl did not start"); goto done; } state = 0; }
	if (!P->html) P->pre = 1, add(PRE);
	for (n = 0, total = 0, painted = 0; ; ) {
		w[0].fd = fd_; w[1].fd = 0; w[0].ev = w[1].ev = 1; w[0].re = w[1].re = 0; r = sys(NR_poll, w, tty_ && fd_ ? 2 : 1, -1, 0); if (r < 0) break;
		if (w[1].re) { int k = key(50); if (k == 27 || k == 3 || k == 'q') { copy(P->note, "stopped", 90); break; } }
		if (!w[0].re) continue;
		if (state) { char *q = scratch + 1200; if ((r = sys(NR_read, fd_, q, 700)) <= 0) break; total += r; { char c[700]; memcpy(c, q, r); for (i = 0; i < r; i++) feed(c[i]); }	/* tag() uses scratch */
			if (P->full) { copy(P->note, "the page is longer than the memory here: this is its beginning", 90); break; }
			if (tty_ && !painted) { rows(0); if ((int)P->nrow >= H) painted = 1, draw(); } if (tty_ && (total >> 13) != ((total - r) >> 13)) { pf("\033[%u;%uH\033[0;48;5;236;38;5;252m %u KB \033[0m", H, W - 10, total >> 10); flush(); } continue; }
		if (n >= 1100) n = shorter(b, n);
		if (n >= 1100 || (r = sys(NR_read, fd_, b + n, 1100 - n)) <= 0) { b[n] = 0; copy(P->title, "This page did not come", 80); P->html = 1; P->pre = 0; inside("<p>"); { char m[200]; copy(m, begins(b, "http/") ? "The answer of the server is of a kind that is not understood." : n ? b : "The server sent nothing.", 200); str(m); } break; }
		n += r; b[n] = 0; if (n > 5 && !begins(b, "http/")) continue; if (!(h = strstr(b, "\r\n\r\n"))) continue;
		*h = 0; h += 4; code = num(b + 9, NULL); for (e = b; (e = strchr(e, '\n')); ) {
			e++; if (begins(e, "location:") && code / 100 == 3 && hops < 8) { char to[URLLEN + 4], from[URLLEN + 4]; for (p = e + 9; *p == ' '; p++) ; for (i = 0; p[i] && p[i] != '\r'; i++) ; p[i] = 0; copy(from, url, URLLEN); resolve(to, from, p); hang(); hops++; if (begins(from, "https:") && !begins(to, "https:")) { copy(P->title, "Stopped", 80); inside("<p>The page leads from https to an address without encryption: "); fresh('a', to, NULL); code2(ITEM, 0); str(to); add(OFF); goto done; } copy(url, to, URLLEN); if (code != 307 && code != 308) post = NULL; goto again; }
			if (begins(e, "content-type:")) { for (p = e + 13; *p == ' '; p++) ; for (i = 0; p[i] && p[i] != '\r'; i++) ; { char s = p[i]; p[i] = 0; copy(P->type, p, 40); if (strstr(p, "8859-") || strstr(p, "1252")) P->latin = 1; p[i] = s; } }
		}
		if (P->type[0] && !begins(P->type, "text/html") && !begins(P->type, "application/xhtml")) { if (!begins(P->type, "text/") && !strstr(P->type, "json") && !strstr(P->type, "xml") && !strstr(P->type, "javascript")) { char m[60]; copy(m, P->type, 60); copy(P->title, "Not a page", 80); inside("<p>This is a file ("); str(m); inside("), not a page. Go back and press <b>d</b> on its link to save it."); break; } P->html = 0; P->pre = 1; add(PRE); }
		if (code >= 400) copy(P->note, "the server says: ", 90), copy(P->note + 17, b + 9, 60), (p = strchr(P->note, '\r')) ? *p = 0 : 0;
		{ char rest[1101]; i = b + n - h; memcpy(rest, h, i); state = 1; for (n = 0; n < i; n++) feed(rest[n]); }
	}
done:	if (fd_ == 0) fd_ = -1; hang(); if (P->amp && !P->st) flush_ent(); P->title_on = 0; rows(1);
	if (state && P->n < 1500 && begins(P->url, "http") && (seek("enable javascript", 0) >= 0 || seek("javascript is ", 0) >= 0)) copy(P->note, "this site only lets browsers with JavaScript in, and WebLyne has none", 90);
	return 0;
}
/* ---- the screen ---- */
static int draw(void)
{
	int y; u32 i; struct state s; char m[120]; struct item *t; if (!tty_) return 0; i = P->title_n ? cut(P->title, W - 14) : 0;
	if (env("DESKTOP") && !P->named) { P->named = 1; ps("\033]2;WebLyne: "); { char *p; for (p = P->title, i = cut(p, 24); i--; ) pc(*p++); } ps("\007"); }	/* the window's name */
	pf("\033[?25l\033[H\033[0;48;5;125;38;5;231;1m WebLyne \033[0;48;5;236;38;5;255m "); if (P->title[0]) { char *p; for (p = P->title, i = cut(p, W - 12); i--; ) pc(*p++); } else { u32 k; (void)k; safe(P->url, W - 12); } ps("\033[K\033[0m");
	for (y = 0; y < H - 2; y++) { pf("\033[%u;1H", y + 2); if (top + y < (int)P->nrow) { s = ROW(top + y)->s; line(ROW(top + y)->at, &s, 1, 0, NULL); } ps("\033[K"); }
	if (P->note[0]) copy(m, P->note, 110); else if (cur >= 0 && (t = item(cur))) { if (t->kind == 'a') { for (i = 0; t->a[i] && i < 110; i++) m[i] = (u8)t->a[i] < 32 || t->a[i] == 127 ? '?' : t->a[i]; m[i] = 0; } else copy(m, t->kind == 's' ? "Enter sends the form" : t->kind == 't' || t->kind == 'p' ? "Enter writes into it" : t->kind == 'i' ? "Enter shows the picture" : "Enter changes it", 110); } else copy(m, P->url, 110);
	m[cut(m, W > 24 ? W - 10 : 14)] = 0; bottom(m); pf("\033[%u;%uH\033[0;48;5;236;38;5;252m%3u%% \033[0m", H, W - 5, P->nrow <= (u32)H - 2 ? 100 : (u32)(top + H - 2) * 100 / P->nrow > 100 ? 100 : (top + H - 2) * 100 / P->nrow); flush(); P->note[0] = 0; return 0;
}
enum { UP = 256, DOWN, RIGHT, LEFT, HOME, END, PGUP, PGDN, BACK, CLICK, SIZE, WUP, WDOWN }; static int mx, my;
static int byte(int wait) { u8 c; struct { int fd; short ev, re; } p = { 0, 1, 0 }; if (sys(NR_poll, &p, 1, wait) <= 0) return -2; return sys(NR_read, 0, &c, 1) == 1 ? c : -1; }
static int key(int wait)	/* -1: the terminal has gone; -2: nothing came */
{
	int c = byte(wait), v[3] = { 0 }, n = 0, mouse = 0; if (c != 27) return c; if ((c = byte(40)) == -2) return 27; if (c != '[' && c != 'O') return 0;
	for (; ; ) { c = byte(40); if (c == '<') mouse = 1; else if (c >= '0' && c <= '9') { if (n < 3 && v[n] < 5000) v[n] = v[n] * 10 + c - '0'; } else if (c == ';') n++; else break; }
	if (mouse) { mx = v[1] - 1; my = v[2] - 1; return c != 'M' ? 0 : v[0] == 64 ? WUP : v[0] == 65 ? WDOWN : v[0] == 0 ? CLICK : 0; }
	switch (c) { case 'A': return UP; case 'B': return DOWN; case 'C': return RIGHT; case 'D': return LEFT; case 'H': return HOME; case 'F': return END; case 'Z': return BACK; case '~': return v[0] == 5 ? PGUP : v[0] == 6 ? PGDN : v[0] == 1 || v[0] == 7 ? HOME : v[0] == 4 || v[0] == 8 ? END : 0; } return 0;
}
static int measure(void) { u16 w[4] = { 0 }; int ow = W, oh = H; sys(NR_ioctl, 1, 0x5413, w); W = w[1] > 19 ? w[1] : 80; H = w[0] > 4 ? w[0] : 24; if (W > 200) W = 200; return W != ow || H != oh; }
static int ask(const char *q, char *b, u32 max, int secret)	/* a line at the bottom: 1 when it was finished with Enter */
{
	int c; u32 n = strlen(b), k, l, i;
	for (;;) {
		k = chars(b); l = W - strlen(q) - 4; pf("\033[%u;1H\033[0;48;5;236;38;5;255;1m %s\033[0;48;5;236;38;5;255m ", H, q); i = k > l ? cut(b, k - l) : 0; for (; b[i]; i++) pc(secret ? '*' : b[i]); ps("\033[K\033[?25h"); flush();
		if ((c = key(-1)) == -1) return 0; if (c == '\r' || c == '\n') return 1; if (c == 27 || c == 3) return 0;
		if (c == 127 || c == 8) { while (n && (b[--n] & 0xc0) == 0x80) ; } else if (c == 21) n = 0; else if (c >= 32 && c < 256 && c != 127 && n + 1 < max) b[n++] = c; b[n] = 0;
	}
}
static int push_enc(char *o, u32 *n, u32 max, const char *s) { static const char hex[] = "0123456789ABCDEF"; for (; *s; s++) { u8 c = *s; if (*n + 4 > max) return -1; if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '-' || c == '_' || c == '.') o[(*n)++] = c; else if (c == ' ') o[(*n)++] = '+'; else o[(*n)++] = '%', o[(*n)++] = hex[c >> 4], o[(*n)++] = hex[c & 15]; } o[*n] = 0; return 0; }
static int place(const char *u)	/* to the part of this page that u names: 0 when it names another page */
{
	const char *f = strchr(u, '#'), *g = P->url; u32 n = f ? f - u : 0, i, h; if (!f || strncmp(u, g, n) || (g[n] && g[n] != '#')) return 0;
	h = hash(f + 1); for (i = 0; i < P->nids && P->ids[i].hash != h; i++) ; if (i < P->nids) { u32 a = P->ids[i].at; while (a < P->n && at(a) <= ' ') a += at(a) == IN ? 2 : at(a) == ITEM || at(a) == FIELD || at(a) == COL ? 3 : 1; top = row_of(a < P->n ? a : P->n - 1); } else if (!f[1] || !strcmp(f, "#top")) top = 0; else copy(P->note, "there is no such place in this page", 90); return 1;
}
static char *trail;	/* the addresses of the pages before, 16 of them */
static void forget(int first) { if (first) memmove(trail, trail + 512, 15 * 512), memmove(past, past + 1, 15 * sizeof *past); npast--; if (!npast) sys(NR_munmap, trail, 8192), trail = NULL; }
static void push(void) { if (!trail && !(trail = get(8192))) return; if (npast == 16) forget(1); copy(trail + npast * 512, P->url, URLLEN); past[npast++] = top; }
static void visit(const char *url, const char *post, int remember)
{
	char u[URLLEN + 4]; copy(u, url, URLLEN);
	if (remember && P) push();
	load_page(u, post); if (P && !post && strchr(u, '#')) { char note[100]; copy(note, P->note, 100); place(P->url); if (note[0]) copy(P->note, note, 100); }
	else if (P && P->main && P->main < P->n) { int r = row_of(P->main); if (r > (H - 2) / 2) { top = r; if (!P->note[0]) copy(P->note, "the menus of this page are above", 90); } }
}
static void send_form(struct item *by)
{
	char *o = get(4096), *u; u32 n = 0; struct item *t; struct form *f = P->forms; int k = by->form; if (!o) { copy(P->note, "not enough memory", 90); return; } while (f && --k > 0) f = f->next; if (!f || !by->form) { sys(NR_munmap, o, 4096); copy(P->note, "this button belongs to no form", 90); return; }
	u = o + 3000; copy(u, f->action, URLLEN); if (!f->post) { char *q = strchr(u, '?'); if (q) *q = 0; if ((q = strchr(u, '#'))) *q = 0; }
	for (t = P->items; t; t = t->next) if (t->form == by->form && t->a[0] && t->kind != 'a' && (t == by || t->kind == 't' || t->kind == 'p' || t->kind == 'h' || ((t->kind == 'c' || t->kind == 'r') && t->on))) { if (n) o[n++] = '&'; if (push_enc(o, &n, 2900, t->a) || (o[n++] = '=', o[n] = 0, push_enc(o, &n, 2900, t->b))) break; }
	if (f->post) visit(u, o, 1); else if (strlen(u) + n + 2 > URLLEN) copy(P->note, "that is too much for an address", 90); else { u32 l = strlen(u); u[l] = '?'; memcpy(u + l + 1, o, n + 1); visit(u, NULL, 1); }
	sys(NR_munmap, o, 4096);
}
static int place_(const char *u) { u32 t = top; int r; push(); r = place(u); if (!r) { if (npast) forget(0); top = t; } else cur = -1; return r; }
static int run2(const char *url)	/* curl URL | view, or view FILE: 0 when there was a picture */
{
	int p[2], a = 0, b, st = 1, k; char *c[] = { "curl", "-sSL", (char *)url, NULL }, *v[] = { "view", "-", NULL }, pc_[120], pv[120]; int far = scheme(url);
	whereis("curl", pc_); whereis("view", pv); if (!far) v[1] = (char *)url; else if (sys(NR_pipe2, p, 02000000) < 0) return 1;
	if (far && !(a = vfork())) { sys(NR_dup2, p[1], 1); sys(NR_execve, pc_, c, environ); sys(NR_exit, 127); }
	if (!(b = vfork())) { if (far) sys(NR_dup2, p[0], 0); sys(NR_execve, pv, v, environ); sys(NR_exit, 127); }
	if (far) sys(NR_close, p[0]), sys(NR_close, p[1]);
	while (b > 0 && !sys(NR_wait4, b, &st, 1, 0)) { k = key(100); if (k == 3 || k == 27 || k == 'q' || k == 'b') { sys(NR_kill, b, 15); if (a > 0) sys(NR_kill, a, 15); } }
	if (a > 0) sys(NR_kill, a, 15), sys(NR_wait4, a, &k, 0, 0); return st;
}
static void picture(const char *url)	/* on the whole screen, until a key */
{
	static char u[URLLEN + 4], here[URLLEN + 4]; u32 i[16] = { 0 }; int t = top, c = cur, gone = 0, k; copy(u, url, URLLEN);
	if (sys(NR_sysinfo, i) >= 0 && i[5] < 150000 && begins(P->url, "http")) copy(here, P->url, URLLEN), drop(), gone = 1;	/* the text comes again afterwards */
	ps("\033[0m\033[2J\033[H"); bottom("Loading the picture, Esc stops"); ps("\033[H"); flush(); run2(u); bottom("Any key: back to the page"); while ((k = key(400)) == -2) ; ps("\033[2J"); flush();
	if (gone) { visit(here, NULL, 0); top = t; cur = c; }
}
static int is_picture(const char *u)	/* by its name; the page about a picture in a wiki has such a name, too */
{ u32 n = strcspn_(u, "?#"); return !strstr(u, "/wiki/") && !strstr(u, "File:") && ((n > 4 && (begins(u + n - 4, ".jpg") || begins(u + n - 4, ".png"))) || (n > 5 && begins(u + n - 5, ".jpeg"))); }
static void follow(int n)
{
	struct item *t = item(n), *q; char b[204]; if (!t) return;
	if (t->kind == 'i' || (t->kind == 'a' && is_picture(t->a))) { picture(t->a); return; }
	if (t->kind == 'a') { if (scheme(t->a) && !begins(t->a, "http")) { copy(P->note, "only http and https lead anywhere from here", 90); return; } if (strchr(t->a, '#') && place_(t->a)) return; visit(t->a, NULL, 1); return; }
	if (t->kind == 's') { send_form(t); return; } if (t->kind == 'c') { t->on = !t->on; return; }
	if (t->kind == 'r') { for (q = P->items; q; q = q->next) if (q->kind == 'r' && q->form == t->form && !strcmp(q->a, t->a)) q->on = 0; t->on = 1; return; }
	copy(b, t->b, 200); if (ask("Text:", b, 200, t->kind == 'p')) { const char *s = keep(b); int i; if (!s) return; t->b = s; for (q = t->next, i = n + 1; q && (q->kind == 'h' || q->form != t->form); q = q->next) i++; if (q) cur = i; else if (t->form) send_form(t); }	/* on to the next field; the last one sends */
}
static void step(int d)	/* to the next link: the first one on the screen, when none of those there is chosen */
{
	int n = cur, r = -1; struct item *t; if (!P->nitem) return; if (n >= 0 && (t = item(n))) { r = row_of(t->at); if (r < top || r >= top + H - 2) n = -1; }
	if (n < 0) { n = d > 0 ? 0 : P->nitem - 1; for (; (t = item(n)); n += d) { if (t->kind == 'h') { if (n + d < 0) return; continue; } r = row_of(t->at); if (d > 0 ? r >= top : r < top + H - 2) break; if (n + d < 0) return; } if (!t) return; }
	else do n += d; while (n >= 0 && (t = item(n)) && t->kind == 'h');
	if (n < 0 || !(t = item(n))) return; cur = n; r = row_of(t->at); if (r < top || r >= top + H - 2) top = r - (H - 2) / 2;
}
static int seek(const char *s, u32 from) { u32 i, j, k; for (i = from; i < P->n; i++) { for (j = i, k = 0; s[k] && j < P->n; ) { int c = at(j); if (c == ITEM || c == FIELD || c == COL) { j += 3; continue; } if (c == IN) { j += 2; continue; } if (c < 32 && c != '\n') { j++; continue; } if (low(c) != low(s[k])) break; j++; k++; } if (!s[k]) return row_of(i); } return -1; }
static void address(char *b)	/* what was typed: an address, a file, or words to look for */
{
	char u[URLLEN + 4]; u32 n; struct stat64 st; if (!b[0]) return; if (begins(b, "http://") || begins(b, "https://") || begins(b, "about:") || !strcmp(b, "-")) { visit(b, NULL, 1); return; }
	{ char *f = strchr(b, '#'); int ok; if (f) *f = 0; ok = sys(NR_stat64, b, &st) >= 0 && ISREG(st.mode); if (f) *f = '#'; if (ok) { visit(b, NULL, 1); return; } }
	if (strchr(b, ' ') || !strchr(b, '.')) { memcpy(u, "https://en.wikipedia.org/w/index.php?ns0=1&search=", 51); n = 50; push_enc(u, &n, URLLEN, b); visit(u, NULL, 1); return; }
	n = strlen(b); { const char *e = b; while (*e && *e != '/' && *e != ':') e++; int here = e - b > 6 && !strncmp(e - 6, ".local", 6); const char *d = b; while ((*d >= '0' && *d <= '9') || *d == '.') d++; if (d == e) here = 1; copy(u, here ? "http://" : "https://", 9); }	/* the boards of this network have no https */
	copy(u + strlen(u), b, URLLEN - 10); visit(u, NULL, 1);
}
static void save_link(void)
{
	struct item *t = item(cur); char *a[4], path[120]; int pid, st = 0; if (!t || (t->kind != 'a' && t->kind != 'i') || !begins(t->a, "http")) { copy(P->note, "choose a link first, with Tab", 90); return; }
	bottom("Saving, Ctrl-C stops"); a[0] = "wget"; a[1] = "-q"; a[2] = (char *)t->a; a[3] = NULL; whereis("wget", path); if (!(pid = vfork())) { sys(NR_execve, path, a, environ); sys(NR_exit, 127); }
	while (pid > 0 && !sys(NR_wait4, pid, &st, 1, 0)) if (key(100) == 3) sys(NR_kill, pid, 15); copy(P->note, st ? "it could not be saved" : "saved in this directory", 90);
}
static void remember(void)
{
	char *l = get(4096); long n = l ? load(MARKS, l, 4095) : 0; int fd; const char *p; char h[URLLEN + 8]; u32 k = 6; memcpy(h, "href=\"", 7); for (p = P->url; *p; p++) if (*p != '"' && *p != '<' && *p != '>') h[k++] = *p; h[k++] = '"'; h[k] = 0;
	if (n > 0) { char *q, *z; l[n] = 0; if ((q = strstr(l, h))) { while (q > l && q[-1] != '\n') q--; for (z = q; *z && *z++ != '\n'; ) ; memmove(q, z, strlen(z) + 1); fd = store(MARKS, l, strlen(l)); sys(NR_munmap, l, 4096); copy(P->note, fd < 0 ? "the list could not be written" : "taken out of the list of the start page", 90); return; } } if (l) sys(NR_munmap, l, 4096);
	fd = sys(NR_open, MARKS, 02101, 0600); if (fd < 0) { copy(P->note, "the list could not be written", 90); return; } ofd = fd; ps("<li><a href=\""); for (p = P->url; *p; p++) if (*p != '"' && *p != '<' && *p != '>') pc(*p); ps("\">"); for (p = P->title[0] ? P->title : P->url; *p; p++) if (*p != '<' && *p != '&') pc(*p); ps("</a>\n"); flush(); ofd = 1; sys(NR_close, fd); copy(P->note, "kept: it is on the start page (~)", 90);
}
static void leave(int sig) { if (tty_) { ps("\033[0m\033[?1000l\033[?1006l\033[?25h\033[?1049l"); flush(); sys(NR_ioctl, 0, 0x5402, &was); } if (pid_ > 0) sys(NR_kill, pid_, 15); sys(NR_exit, sig ? 128 + sig : 0); }
static int dump(const char *u)
{
	u32 i; int n = 0; struct state s; struct item *t; W = (int)width(1); if (!W) W = 78; if (load_page(u, NULL)) return 1; if (P->title[0]) pf("%s\n\n", P->title);
	for (i = 0; i < P->nrow; i++) { u32 a = ROW(i)->at, e = i + 1 < P->nrow ? ROW(i + 1)->at : P->n, c, k, x = 0; s = ROW(i)->s; a = prep(a, &s); if (a < e && at(a) != '\n') for (k = 0; k < s.in && k < (u32)W / 2; k++) pc(' '), x++; while (a < e) { u32 b = a; c = letter(&a); if (c == '\n') break; if (c == ITEM) { x += marker(a); a += 2; pf("[%d]", ((at(b + 1) & 63) << 6 | (at(b + 2) & 63)) + 1); } else if (c == FIELD) { struct item *f = item((at(a) & 63) << 6 | (at(a + 1) & 63)); a += 2; if (f) pf(f->kind == 's' ? "<%s>" : f->kind == 'c' || f->kind == 'r' ? f->on ? "(x)" : "( )" : "[%s____]", f->b); } else if (c == IN) a++; else if (c == COL) { u32 q = column(x, at(a + 1) - 0x40); a += 2; for (; x < q - 2; x++) pc(' '); ps("\xe2\x94\x82 "); x = q; } else if (c == RULE) ps("----------------"); else if (c >= 32) for (x += wide(c); b < a; b++) pc(at(b)); } pc('\n'); }
	for (t = P->items, n = 1; t; t = t->next, n++) if (t->kind == 'a' || t->kind == 'i') { pf(n == 1 ? "\n%4d  " : "%4d  ", n); safe(t->a, 1000); pc('\n'); }
	flush(); i = 0; if (P->note[0]) { ofd = 2; ps("weblyne: "); safe(P->note, 100); pc('\n'); flush(); i = 1; } return i;
}
#include "view.c"
int weblyne_main(int c, char **v)
{
	struct termios raw; int k, r, i, going = 1; static char find[60], b[URLLEN + 4]; const char *first = "about:start"; me = "weblyne";
	if (c > 1 && !strcmp(v[1], "-d")) { if (c != 3) goto use; first = v[2]; tty_ = 0; } else { if (c > 2 || (c == 2 && v[1][0] == '-' && v[1][1])) { use: return usage(); } if (c == 2) first = v[1]; tty_ = term(0, &was) && term(1, NULL); }
	copy(b, first, URLLEN); { struct stat64 st; if (!scheme(b) && strcmp(b, "-") && sys(NR_stat64, b, &st) < 0 && strchr(b, '.')) { char u[URLLEN + 4]; copy(u, strstr(b, ".local") ? "http://" : "https://", 9); copy(u + strlen(u), b, URLLEN - 10); copy(b, u, URLLEN); } }
	if (!tty_) return dump(b);
	{ static const u8 s[] = { 1, 2, 3, 15 }; u32 sa[5] = { (u32)leave, 0, 0, 0, 0 }; for (i = 0; i < 4; i++) sys(NR_sigaction, s[i], sa, 0, 8); sa[0] = 1; sys(NR_sigaction, 13, sa, 0, 8); }
	raw = was; raw.i = 0; raw.l = 0; raw.cc[6] = 1; raw.cc[5] = 0; sys(NR_ioctl, 0, 0x5402, &raw); ps("\033[?1049h\033[?1000h\033[?1006h\033[2J"); measure(); visit(b, NULL, 0);
	while (going && P) {
		int page = H - 2, last; last = (int)P->nrow > page ? (int)P->nrow - page : 0; if (top > last) top = last; if (top < 0) top = 0; draw();
		while ((k = key(400)) == -2) if (measure()) { u32 where = P->nrow ? ROW(top)->at : 0; rows(1); top = row_of(where); ps("\033[2J"); break; }
		switch (k) {
		case -1: case 'q': case 'Q': case 3: going = 0; break;
		case UP: case 'k': top--; break; case DOWN: case 'j': top++; break; case WUP: top -= 3; break; case WDOWN: top += 3; break;
		case PGUP: top -= page - 1; break; case PGDN: case ' ': case 'f': top += page - 1; break; case HOME: top = 0; break; case END: case 'G': top = last; break;
		case 9: case 'n': step(1); break; case BACK: case 'p': step(-1); break;
		case '\r': case '\n': case RIGHT: if (cur >= 0) follow(cur); else step(1); break;
		case CLICK: if (!my) address(memcpy(b, "about:start", 12)); else if (my <= page && top + my - 1 < (int)P->nrow) { struct state s = ROW(top + my - 1)->s; r = -1; line(ROW(top + my - 1)->at, &s, 0, mx, &r); if (r >= 0) cur = r, draw(), follow(r); } break;
		case 'b': case LEFT: case 127: case 8: if (npast) { u32 t; copy(b, trail + (npast - 1) * 512, URLLEN); t = past[npast - 1]; forget(0); if (strcmp(b, P->url)) visit(b, NULL, 0); cur = -1; top = t; } else copy(P->note, "this was the first page", 90); break;
		case 'g': case 12: b[0] = 0; if (ask("Address or words:", b, 300, 0)) address(b); break;
		case '/': find[0] = 0; if (!ask("Find:", find, 60, 0)) break;	/* fall through */
		case '.': if (find[0]) { r = seek(find, top + (k == '.') < (int)P->nrow ? ROW(top + (k == '.'))->at : 0); if (r < 0) r = seek(find, 0); if (r < 0) copy(P->note, "not found", 90); else top = r; } break;
		case ']': case '[': for (i = top + (k == ']' ? 1 : -1); i >= 0 && i < (int)P->nrow; i += k == ']' ? 1 : -1) { struct state s = ROW(i)->s; int before = s.head; prep(ROW(i)->at, &s); if (s.head && !before) { top = i; break; } } if (i < 0 || i >= (int)P->nrow) copy(P->note, "no more headings", 90); break;
		case 'r': i = top; copy(b, P->url, URLLEN); visit(b, NULL, 0); top = i; break; case 'd': save_link(); break; case 'm': remember(); break; case '~': visit("about:start", NULL, 1); break; case 'h': case '?': visit("about:help", NULL, 1); break;
		}
	}
	leave(0); return 0;
}
__asm__(".pushsection .rodata.applets,\"a\"\n.balign 4\n.global applets\napplets: .word 9f-., weblyne_main-., 8f-., view_main-., 0, 0\n8: .asciz \"view\", \"[-w COLUMNS] [-t LINES] [FILE | -]|shows a picture in the terminal: PNG, JPEG, PGM, PPM\"\n9: .asciz \"weblyne\", \"[-d] [URL | FILE]|a browser: text, links and forms; -d prints the page as text\"\n.popsection\n");
