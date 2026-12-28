/* notes: pages of notes in the browser, with links between them. Each page is a plain file, /data/notes/NAME.txt.
 * notes on [PASSWORD]    makes the page http://pico.local/notes/      notes off    takes it away; the files stay
 * What a page was before its last change, or before it was deleted, is in /data/notes/.old */
#include "../page.h"
#define MOST 40000	/* letters in a page */
static char path[80];
static const char *file(const char *name) { snprintf(path, sizeof path, "%s.txt", name); return path; }
static char *load(const char *f, int *n)
{ struct stat st; FILE *h; char *b; *n = 0; if (stat(f, &st) || st.st_size > MOST + 100 || !(b = malloc(st.st_size + 1)) || !(h = fopen(f, "r"))) return NULL; *n = fread(b, 1, st.st_size, h); fclose(h); b[*n] = 0; return b; }
static unsigned mark(const char *b, int n) { unsigned h = 2166136261u; while (n--) h = (h ^ (unsigned char)*b++) * 16777619u; return h; }	/* tells whether somebody changed it meanwhile */
static int list(void)
{
	DIR *d = opendir("."); struct dirent *e; struct stat st; int n = 0, l; if (!d) return no("500 Error", "no /data/notes"); head("application/json"); printf("[");
	while ((e = readdir(d))) if (e->d_name[0] != '.' && (l = strlen(e->d_name)) > 4 && !strcmp(e->d_name + l - 4, ".txt") && !stat(e->d_name, &st)) { if (n++) putchar(','); putchar('['); quoted(e->d_name, l - 4); printf(",%u]", st.st_mtime); } closedir(d); puts("]"); return 0;
}
static int get(const char *f) { int n; char *b = load(f, &n); if (!b) return no("404 Not Found", "there is no such page"); head("application/json"); printf("{\"mark\":\"%08x\",\"text\":", mark(b, n)); quoted(b, n); puts("}"); return 0; }
static int same(const char *name, const char *want)	/* is it still what this browser has seen? "new": it must not exist */
{ int n; char *b = load(file(name), &n), h[12]; if (!b) return !strcmp(want, "new"); sprintf(h, "%08x", mark(b, n)); free(b); return !strcmp(h, want); }
static void keep(const char *name) { char old[88]; mkdir(".old", 0700); snprintf(old, sizeof old, ".old/%s.txt", name); rename(file(name), old); }
static int put(const char *name)
{
	char want[16]; int n, fd, k; char *t; line(want, sizeof want); if (!same(name, want)) return no("409 Changed", !strcmp(want, "new") ? "there is a page with this name already" : "somebody else has changed this page meanwhile");
	if (!(t = rest(MOST, &n))) return no("413 Too long", "a page has up to 40000 letters; make two of it"); if (room() < n / 1024 + 100) return no("507 Full", "there is no room on the board");
	if ((fd = open(".new", O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) return no("500 Error", "cannot write"); k = write(fd, t, n); close(fd); if (k != n) { unlink(".new"); return no("507 Full", "there is no room on the board"); }
	if (strcmp(want, "new")) keep(name); if (rename(".new", file(name))) return no("500 Error", "cannot write"); head("text/plain"); printf("%08x\n", mark(t, n)); return 0;
}
static int small(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static char *within(char *s, const char *w) { int i; for (; *s; s++) { for (i = 0; w[i] && small(s[i]) == small(w[i]); i++) ; if (!w[i]) return s; } return NULL; }
static int find(const char *w)		/* the pages that have this text, each with the first line where it stands */
{
	DIR *d = opendir("."); struct dirent *e; int n = 0, l, k; if (!d || !*w) return no("400 Bad", "what?"); head("application/json"); printf("[");
	while ((e = readdir(d))) if (e->d_name[0] != '.' && (l = strlen(e->d_name)) > 4 && !strcmp(e->d_name + l - 4, ".txt")) {
		char *b = load(e->d_name, &k), *at = b ? within(b, w) : NULL; e->d_name[l - 4] = 0;
		if (at || within(e->d_name, w)) { if (n++) putchar(','); putchar('['); quoted(e->d_name, 64); putchar(','); if (at) { char *a = at; while (a > b && a[-1] != '\n' && at - a < 60) a--; while ((*a & 0xc0) == 0x80) a++; for (k = 0; a[k] && a[k] != '\n' && k < 140; k++) ; while (k && (a[k] & 0xc0) == 0x80) k--; quoted(a, k); } else quoted("", 0); putchar(']'); } free(b);
	}
	closedir(d); puts("]"); return 0;
}
int main(int c, char **v)
{
	const char *what = getenv("QUERY_STRING"), *how = getenv("REQUEST_METHOD"); char name[128], to[128];
	if (!how) {
		if (c > 1 && !strcmp(v[1], "on")) return page_on("notes", c > 2 ? v[2] : NULL, 1); if (c > 1 && !strcmp(v[1], "off")) return page_off("notes");
		fprintf(stderr, "usage: notes on [PASSWORD] | off      the pages are the files in /data/notes\n"); return 2;
	}
	if (chdir("/data/notes")) return no("500 Error", "notes on makes this page"); if (strcmp(how, "POST")) return no("405 Not so", "the page sends this with POST"); if (!allowed()) return 0;
	if (!strcmp(what, "list")) return list(); line(name, sizeof name); if (!strcmp(what, "find")) return find(name);
	if (!good_name(name)) return no("400 Bad", "a name has up to 60 letters, and none of / \\ \" < > | ? *");
	if (!strcmp(what, "get")) return get(file(name)); if (!strcmp(what, "put")) return put(name);
	if (!strcmp(what, "old")) { char old[88]; snprintf(old, sizeof old, ".old/%s.txt", name); return get(old); }
	if (!strcmp(what, "del")) { line(to, sizeof to); if (!same(name, to)) return no("409 Changed", "somebody else has changed this page meanwhile"); keep(name); head("text/plain"); return 0; }
	if (!strcmp(what, "ren")) { char from[80]; line(to, sizeof to); if (!good_name(to) || !same(to, "new")) return no("409 Taken", "this name is not possible, or it is taken"); strcpy(from, file(name)); if (rename(from, file(to))) return no("404 Not Found", "there is no such page"); head("text/plain"); return 0; }
	return no("400 Bad", "what?");
}
