/* stock: what is in the workshop, where it lies, how many there are, and what has to be bought; in the browser.
 * stock on [PASSWORD]    makes the page http://pico.local/stock/      stock off    takes it away
 * stock WORD             finds things in the terminal
 * All of it is one table for any spreadsheet, /data/stock/stock.csv: name,place,count,least,note. "least": buy more below this */
#include "../page.h"
#define FIRST "name,place,count,least,note"
static int all(void)
{ FILE *f = fopen("stock.csv", "r"); int n; char b[512]; printf("Content-Type: text/csv; charset=utf-8\n\n"); if (!f) { puts(FIRST); return 0; } while ((n = fread(b, 1, sizeof b, f)) > 0) fwrite(b, 1, n, stdout); fclose(f); return 0; }
static int change(void)			/* two lines: how it was ("" for a new thing), how it shall be ("" to remove it) */
{
	char old[400], new_[400], l[400]; FILE *f, *o; int i, done = 0; struct stat st; line(old, sizeof old); line(new_, sizeof new_); if (room() < 100) return no("507 Full", "there is no room on the board");
	for (i = 0; mkdir(".lock", 0700) && i < 40; i++) { if (!stat(".lock", &st) && time(NULL) - (int)st.st_mtime > 20) rmdir(".lock"); usleep(50000); }	/* one after the other */
	f = fopen("stock.csv", "r"); if (!(o = fopen(".new", "w"))) { rmdir(".lock"); return no("500 Error", "cannot write"); } if (!f) fprintf(o, "%s\n", FIRST);
	while (f && fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; if (!done && *old && !strcmp(l, old)) { done = 1; if (*new_) fprintf(o, "%s\n", new_); } else if (*l) fprintf(o, "%s\n", l); }
	if (f) fclose(f); if (!*old && *new_) fprintf(o, "%s\n", new_), done = 1; i = ferror(o); fclose(o); if (done && !i) rename(".new", "stock.csv"); else unlink(".new"); rmdir(".lock");
	return i ? no("507 Full", "there is no room on the board") : done ? all() : no("409 Changed", "somebody else has changed this meanwhile");
}
static int small(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int search(const char *w)
{
	char l[400], *s; int n = 0, i; FILE *f = fopen("/data/stock/stock.csv", "r"); if (!f) { fprintf(stderr, "stock: nothing is written down yet: stock on makes the page\n"); return 1; } fgets(l, sizeof l, f);
	while (fgets(l, sizeof l, f)) for (s = l; *s; s++) { for (i = 0; w[i] && small(s[i]) == small(w[i]); i++) ; if (!w[i]) { fputs(l, stdout); n++; break; } } fclose(f); return !n;
}
int main(int c, char **v)
{
	const char *what = getenv("QUERY_STRING"), *how = getenv("REQUEST_METHOD");
	if (!how) {
		if (c > 1 && !strcmp(v[1], "on")) return page_on("stock", c > 2 ? v[2] : NULL, 1); if (c > 1 && !strcmp(v[1], "off")) return page_off("stock"); if (c == 2 && v[1][0] != '-') return search(v[1]);
		fprintf(stderr, "usage: stock on [PASSWORD] | off | WORD      the table is /data/stock/stock.csv\n"); return 2;
	}
	if (chdir("/data/stock")) return no("500 Error", "stock on makes this page"); if (strcmp(how, "POST")) return no("405 Not so", "the page asks with POST"); if (!allowed()) return 0;
	return !strcmp(what, "all") ? all() : !strcmp(what, "set") ? change() : no("400 Bad", "what?");
}
