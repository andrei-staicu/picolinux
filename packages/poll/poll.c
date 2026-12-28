/* poll: a question for a class or a meeting, answered by telephones and computers in the browser.
 * poll on [PASSWORD]     makes the page http://pico.local/poll/; the password is for the one who asks      poll off
 * The question is in /data/poll/now, the votes in /tmp/poll.votes; each question that was closed is a line in /data/poll/results.csv */
#include "../page.h"
#define VOTES "/tmp/poll.votes"
#define MANY 200			/* people */
static char text[1200], *part[8]; static int parts, state, id;	/* the file `now`: number, 1 open or 0 closed, the question, up to six answers, a line for each */
static int count[6], total;
static int now(void) { FILE *f = fopen("now", "r"); int n; char *p; parts = 0; if (!f) return 0; n = fread(text, 1, sizeof text - 1, f); fclose(f); text[n] = 0; if (sscanf(text, "%d %d", &id, &state) != 2) return 0; for (p = strchr(text, '\n'); p && p[1] && parts < 7; ) { *p++ = 0; part[parts++] = p; p = strchr(p, '\n'); } if (p) *p = 0; return parts > 2; }
static int votes(unsigned who)		/* counts them; the last word of everybody holds. What `who` has said, or -1 */
{
	static struct { unsigned who; int what; } m[MANY]; FILE *f = fopen(VOTES, "r"); unsigned w; int n = 0, i, a, no_, mine = -1; char l[60]; total = 0; memset(count, 0, sizeof count); if (!f) return -1;
	while (fgets(l, sizeof l, f)) if (sscanf(l, "%x %d %d", &w, &no_, &a) == 3 && no_ == id && a >= 0 && a < parts - 1) { for (i = 0; i < n && m[i].who != w; i++) ; if (i == n) { if (n == MANY) continue; m[n++].who = w; } m[i].what = a; }
	fclose(f); for (i = 0; i < n; i++) { count[m[i].what]++; if (m[i].who == who) mine = m[i].what; } total = n; return mine;
}
static int tell(unsigned who, int teacher)
{
	int i, mine; if (!now()) { head("application/json"); puts("{\"id\":0}"); return 0; } mine = votes(who); head("application/json"); printf("{\"id\":%d,\"open\":%d,\"total\":%d,\"mine\":%d,\"question\":", id, state, total, mine); quoted(part[0], 400); printf(",\"answers\":[");
	for (i = 1; i < parts; i++) { if (i > 1) putchar(','); quoted(part[i], 200); } putchar(']'); if (teacher || !state) { printf(",\"count\":["); for (i = 0; i < parts - 1; i++) printf(i ? ",%d" : "%d", count[i]); putchar(']'); } puts("}"); return 0;
}
static int save(void) { FILE *f = fopen(".new", "w"); int i; if (!f) return -1; fprintf(f, "%d %d\n", id, state); for (i = 0; i < parts; i++) fprintf(f, "%s\n", part[i]); fclose(f); return rename(".new", "now"); }
static void cell(FILE *f, const char *s) { fputc('"', f); for (; *s; s++) { if (*s == '"') fputc('"', f); fputc(*s, f); } fputc('"', f); }
static void result(void)		/* a line for the table of results, when somebody has answered */
{ FILE *f; int i; votes(0); if (!total || !(f = fopen("results.csv", "a"))) return; fprintf(f, "%d,", id); cell(f, part[0]); for (i = 1; i < parts; i++) fputc(',', f), cell(f, part[i]), fprintf(f, ",%d", count[i - 1]); fputc('\n', f); fclose(f); }
int main(int c, char **v)
{
	const char *what = getenv("QUERY_STRING"), *how = getenv("REQUEST_METHOD"); char l[300]; int fd, n; unsigned who;
	if (!how) {
		if (c > 1 && !strcmp(v[1], "on")) return page_on("poll", c > 2 ? v[2] : NULL, 1); if (c > 1 && !strcmp(v[1], "off")) return page_off("poll");
		fprintf(stderr, "usage: poll on [PASSWORD] | off      the results are in /data/poll/results.csv\n"); return 2;
	}
	if (chdir("/data/poll")) return no("500 Error", "poll on makes this page"); if (strcmp(how, "POST")) return no("405 Not so", "the page asks with POST");
	if (!strcmp(what, "now") || !strcmp(what, "vote")) {	/* everybody: the first line is a number that the browser has made up for itself */
		line(l, sizeof l); who = strtoul(l, NULL, 16); if (!strcmp(what, "now")) return tell(who, 0);
		line(l, sizeof l); if (!now() || sscanf(l, "%d %d", &fd, &n) != 2 || fd != id || !state || n < 0 || n >= parts - 1) return no("409 Late", "this question is closed"); votes(who); if (total >= MANY) return no("507 Full", "200 people have answered already");
		snprintf(l, sizeof l, "%08x %d %d\n", who, id, n); if ((fd = open(VOTES, O_WRONLY | O_CREAT | O_APPEND, 0600)) < 0) return no("500 Error", "cannot write"); write(fd, l, strlen(l)); close(fd); return tell(who, 0);
	}
	if (!allowed()) return 0;
	if (!strcmp(what, "teach")) return tell(0, 1);
	if (!strcmp(what, "stop")) { if (now()) { state = !state; save(); now(); if (!state) result(); } return tell(0, 1); }
	if (!strcmp(what, "ask")) {
		static char q[1000]; int k = 0; if (now() && state) result(); n = id; parts = 0; while (parts < 7 && k < (int)sizeof q - 210 && line(q + k, 200)) { if (!q[k]) continue; part[parts++] = q + k; k += strlen(q + k) + 1; }
		if (parts < 3) return no("400 Bad", "a question needs two answers or more"); id = time(NULL); if (id <= n) id = n + 1; state = 1; unlink(VOTES); if (save()) return no("500 Error", "cannot write"); return tell(0, 1);
	}
	return no("400 Bad", "what?");
}
