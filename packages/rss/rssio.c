/* rssio COUNT: reads RSS or Atom and prints the first headlines; rssio 0 N: all about the Nth. It keeps one entry at a time, so a feed
 * may be as long as it likes; a title or a text that is longer than its place is cut. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char title[300], text[2500], link[400], date[40], tag[200]; static int at;
enum { NONE, TITLE, TEXT, LINK, DATE };
static char *const to[] = { NULL, title, text, link, date }; static const int room[] = { 0, sizeof title, sizeof text, sizeof link, sizeof date }; static int used[5];	/* how much is in each */
static void add(int what, int c) { int n; if (!what) return; n = used[what]; if (c == ' ' && (!n || to[what][n - 1] == ' ')) return; if (n + 1 < room[what]) to[what][n] = c, to[what][n + 1] = 0, used[what]++; }
static void utf(int what, unsigned c)
{ if ((c < 32 && c != '\n') || (c >= 127 && c < 160) || c > 0x10ffff) c = ' '; if (c == '\n' || c == 160) c = ' '; if (c < 128) add(what, c); else { char u[4]; int k = 0, i; if (c < 2048) u[k++] = 192 | c >> 6; else { if (c < 65536) u[k++] = 224 | c >> 12; else { u[k++] = 240 | c >> 18; u[k++] = 128 | (c >> 12 & 63); } u[k++] = 128 | (c >> 6 & 63); } u[k++] = 128 | (c & 63); if (what && used[what] + k < room[what]) for (i = 0; i < k; i++) add(what, u[i]); } }
static int ahead = -2; static int get(void) { int c = ahead; if (c != -2) { ahead = -2; return c; } return getchar(); }
static int letter(int c)	/* the rest of a letter in UTF-8; what is none becomes a question mark */
{ int k, v; if (c < 0x80) return c; if (c < 0xc2 || c > 0xf4) return '?'; k = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1; v = c & (0x3f >> k); while (k--) { c = get(); if ((c & 0xc0) != 0x80 || c == EOF) { ahead = c; return '?'; } v = v << 6 | (c & 63); } return v; }
static int entity(void)	/* behind & */
{
	static const char *const names[] = { "amp", "&", "lt", "<", "gt", ">", "quot", "\"", "apos", "'", "nbsp", " ", "ndash", "-", "mdash", "-", "rsquo", "'", "lsquo", "'", "ldquo", "\"", "rdquo", "\"", "hellip", "." }; char e[10]; int n = 0, c; unsigned i;
	while ((c = get()) != ';') { if (c == EOF || c == '<' || c == '&' || c <= ' ' || n == 9) { ahead = c; return '?'; } e[n++] = c; } e[n] = 0;
	if (e[0] == '#') { unsigned v = e[1] == 'x' || e[1] == 'X' ? strtoul(e + 2, NULL, 16) : strtoul(e + 1, NULL, 10); return v ? v : '?'; } for (i = 0; i < sizeof names / sizeof *names; i += 2) if (!strcmp(e, names[i])) return names[i + 1][0]; return '?';
}
/* the text of an entry is often HTML, packed once more: its tags go away in a second look */
static void strip(char *s) { char *o = s, *e, *from = s; for (; *s; s++) { if (*s == '<' && (s[1] == '/' || s[1] == '!' || ((s[1] | 32) >= 'a' && (s[1] | 32) <= 'z')) && (e = strchr(s, '>'))) { s = e; if (o > from && o[-1] != ' ') *o++ = ' '; continue; } if (*s == '<' && !strchr(s, '>') && (s[1] | 32) >= 'a') break; if (!strncmp(s, "&nbsp;", 6)) { *o++ = ' '; s += 5; continue; } if (!strncmp(s, "&amp;", 5)) { *o++ = '&'; s += 4; continue; } *o++ = *s; } while (o > from && o[-1] == ' ') o--; *o = 0; }
static void out(const char *s, int width, int in) { int c = in, w; while (*s) { const char *e = s; for (w = 0; *e && *e != ' '; e++) w += (*e & 0xc0) != 0x80; if (c > in && c + w + 1 > width) printf("\n%*s", in, ""), c = in; else if (c > in) putchar(' '), c++; fwrite(s, 1, e - s, stdout); c += w; s = *e ? e + 1 : e; } putchar('\n'); }
int main(int argc, char **argv)
{
	int count = argc > 1 ? atoi(argv[1]) : 10, want = argc > 2 ? atoi(argv[2]) : 0, c, in = 0, where = NONE, n = 0, deep = 0, any = 0;
	while ((c = get()) != EOF) {
		any = 1; if (c == '&') { c = entity(); if (in) utf(where, c); continue; } if (c != '<') { c = letter(c); if (in) utf(where, c); continue; }
		for (at = 0; (c = get()) != EOF && c != '>'; ) { if (at < (int)sizeof tag - 1) tag[at++] = c < 32 ? ' ' : c; if (at == 8 && !strncmp(tag, "![CDATA[", 8)) break; if (at == 3 && !strncmp(tag, "!--", 3)) { int a = 0, b = 0; while ((c = get()) != EOF && !(c == '>' && a == '-' && b == '-')) a = b, b = c; break; } } tag[at] = 0; if (c == EOF) break;
		if (!strncmp(tag, "![CDATA[", 8)) { int a = 0, b = 0, d; while ((d = get()) != EOF) { if (a == ']' && b == ']' && d == '>') { a = b = 0; break; } if (a && in) utf(where, a); a = b; b = letter(d); } continue; }
		{ char *t = tag, *e; int end = *t == '/', self = at && tag[at - 1] == '/'; if (end) t++; for (e = t; *e && *e != ' ' && *e != '/'; e++) ; c = *e; *e = 0;
		  if (!strcmp(t, "item") || !strcmp(t, "entry")) {
			if (!end) { in = 1; title[0] = text[0] = link[0] = date[0] = 0; memset(used, 0, sizeof used); where = NONE; deep = 0; continue; } if (!in) continue; in = 0; n++; where = NONE;
			if (want && n == want) { strip(title); strip(text); printf("\033[1m"); out(title, 76, 0); printf("\033[0m"); if (date[0]) printf("\033[38;5;245m%s\033[0m\n", date); putchar('\n'); if (text[0]) out(text, 76, 0), putchar('\n'); puts(link); return 0; }
			if (!want) { strip(title); printf("\033[38;5;245m%3d\033[0m  ", n); out(title[0] ? title : "(no title)", 76, 5); if (n >= count) return 0; } continue; }
		  if (!in || !strcmp(t, "media:title") ) continue;
		  { int w = !strcmp(t, "title") ? TITLE : !strcmp(t, "description") || !strcmp(t, "summary") || !strcmp(t, "content") || !strcmp(t, "content:encoded") ? TEXT : !strcmp(t, "link") ? LINK : !strcmp(t, "pubDate") || !strcmp(t, "updated") || !strcmp(t, "published") ? DATE : NONE;
		    if (w == LINK && c == ' ' && !end) { char *h = strstr(e + 1, "href="); int alt = !strstr(e + 1, "rel=") || strstr(e + 1, "alternate") != NULL; if (h && (!link[0] || alt)) { char q = h[5]; link[0] = 0; used[LINK] = 0; for (h += 6; *h && *h != q; h++) if (!strncmp(h, "&amp;", 5)) add(LINK, '&'), h += 4; else if (*h > ' ' && *h < 127) add(LINK, *h); } if (self) continue; }
		    if (!w) { if (where == TEXT && !self) deep += end ? -1 : 1; if (where == TEXT) add(TEXT, ' '); continue; } if (end) { where = NONE; continue; } if (self) continue; if (to[w][0] && w != LINK) { where = NONE; continue; } where = w; } }
	}
	if (!n) { fprintf(stderr, any ? "rss: this is no feed\n" : "rss: nothing came\n"); return 1; } if (want) { fprintf(stderr, "rss: there are only %d\n", n); return 1; } return 0;
}
