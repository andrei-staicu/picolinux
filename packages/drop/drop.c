/* drop: files and a piece of text go to the board and from there to any telephone or computer, in the browser.
 * drop on [PASSWORD]     makes the page http://pico.local/drop/      drop off     takes it away
 * The files are in /data/drop. With curl: (echo PASSWORD; echo NAME; cat FILE) | curl --data-binary @- http://pico.local/drop/api?put */
#include "../page.h"
#define SPARE 120	/* KB that always stay free in /data */
static int list(void)
{
	DIR *d = opendir("."); struct dirent *e; struct stat st; int n = 0, k; char t[2048]; FILE *f; if (!d) return no("500 Error", "no /data/drop"); head("application/json"); printf("{\"free\":%d,\"files\":[", room() - SPARE);
	while ((e = readdir(d))) if (e->d_name[0] != '.' && !stat(e->d_name, &st) && S_ISREG(st.st_mode)) { if (n++) putchar(','); putchar('['); quoted(e->d_name, 64); printf(",%u,%u]", st.st_size, st.st_mtime); }
	closedir(d); printf("],\"text\":"); k = 0; if ((f = fopen(".text", "r"))) k = fread(t, 1, sizeof t - 1, f), fclose(f); t[k] = 0; quoted(t, k); puts("}"); return 0;
}
static int put(const char *name)	/* under a name of its own until all of it is here */
{
	char part[24], to[80]; const char *dot; int fd, k, i, left; struct stat st; if (!good_name(name)) return no("400 Bad", "this name is not possible");
	more(); left = in_left + in_n - in_at; if (left > (room() - SPARE) * 1024) return no("507 Full", "there is no room for it");
	sprintf(part, ".part%d", getpid()); if ((fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) return no("500 Error", "cannot write");
	while ((k = more())) { if (write(fd, in_ + in_at, k) != k) { close(fd); unlink(part); return no("507 Full", "there is no room for it"); } in_at = in_n; left -= k; }
	close(fd); if (left) { unlink(part); return no("400 Bad", "it was cut off on the way"); }	/* the other side has gone */
	strcpy(to, name); dot = strrchr(name, '.'); k = dot && dot > name ? dot - name : (int)strlen(name); for (i = 2; !stat(to, &st) && i < 100; i++) snprintf(to, sizeof to, "%.*s-%d%s", k, name, i, name + k);	/* a.jpg, a-2.jpg: nothing is overwritten */
	if (rename(part, to)) { unlink(part); return no("500 Error", "cannot write"); } head("text/plain; charset=utf-8"); puts(to); return 0;
}
int main(int c, char **v)
{
	const char *what = getenv("QUERY_STRING"), *how = getenv("REQUEST_METHOD"); char name[128]; int fd, k; struct stat st;
	if (!how) {
		if (c > 1 && !strcmp(v[1], "on")) return page_on("drop", c > 2 ? v[2] : NULL, 1); if (c > 1 && !strcmp(v[1], "off")) return page_off("drop");
		fprintf(stderr, "usage: drop on [PASSWORD] | off      the files are in /data/drop\n"); return 2;
	}
	if (chdir("/data/drop")) return no("500 Error", "drop on makes this page"); if (strcmp(how, "POST")) return no("405 Not so", "the page sends this with POST"); if (!allowed()) return 0;
	if (!strcmp(what, "list")) return list();
	if (!strcmp(what, "text")) { char *t = rest(2000, &k); if (!t) return no("413 Too long", "a text has up to 2000 letters"); if ((fd = open(".text", O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0 || write(fd, t, k) != k) return no("500 Error", "cannot write"); close(fd); return list(); }
	line(name, sizeof name); if (!strcmp(what, "put")) return put(name);
	if (!good_name(name) || stat(name, &st) || !S_ISREG(st.st_mode)) return no("404 Not Found", "this file is gone");
	if (!strcmp(what, "del")) { if (unlink(name)) return no("500 Error", "it cannot be removed"); return list(); }
	if (strcmp(what, "get") || (fd = open(name, O_RDONLY)) < 0) return no("400 Bad", "what?");
	printf("Content-Type: application/octet-stream\nContent-Length: %u\nContent-Disposition: attachment\nX-Content-Type-Options: nosniff\n\n", st.st_size); fflush(stdout); while ((k = read(fd, in_, sizeof in_)) > 0) if (write(1, in_, k) != k) break; return 0;
}
