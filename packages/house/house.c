/* house: a first page for the house: links, values that commands print, curves, and the machines that lookout watches.
 * house on [PASSWORD]    makes the page http://pico.local/house/; without a password everybody on the network can look
 * house edit             what stands on it: /data/house/house.txt    house off   takes it away */
#include "../page.h"
static char *trim(char *s) { char *e; while (*s == ' ' || *s == '\t') s++; e = s + strlen(s); while (e > s && (unsigned char)e[-1] <= ' ') *--e = 0; return s; }
static void value(const char *cmd)	/* what it prints first */
{
	static char b[700]; char out[24]; FILE *f, *s; int n = 0, r; snprintf(out, sizeof out, "/tmp/house.%d", getpid()); snprintf(b, sizeof b, "%s.sh", out); fflush(stdout);
	if (!(s = fopen(b, "w"))) { quoted("cannot write in /tmp", 99); return; } fprintf(s, "%s\n", cmd); fclose(s); snprintf(b, sizeof b, "timeout 5 sh %s.sh > %s 2>&1", out, out); r = system(b);
	b[0] = 0; if ((f = fopen(out, "r"))) { if (fgets(b, 120, f)) n = strlen(b); fclose(f); } while (n && (unsigned char)b[n - 1] <= ' ') b[--n] = 0;
	if (!n) strcpy(b, r ? "no answer" : "nothing"); quoted(b, 120); unlink(out); snprintf(b, sizeof b, "%s.sh", out); unlink(b);
}
static void places(int *n)		/* lookout writes one line for each: 1 or 0, the name, since when */
{
	char l[160], *name, *since; FILE *f = fopen("/tmp/lookout", "r"); if (!f) { printf("%s[\"text\",\"lookout is not running, so nobody looks after the machines.\"]", (*n)++ ? "," : ""); return; }
	while (fgets(l, sizeof l, f)) { name = strchr(l, '\t'); if (!name) continue; *name++ = 0; since = strchr(name, '\t'); if (!since) continue; *since++ = 0; printf("%s[\"place\",", (*n)++ ? "," : ""); quoted(name, 60); printf(",%d,", l[0] == '1'); quoted(trim(since), 40); putchar(']'); } fclose(f);
}
static int look(void)
{
	char l[600], title[80] = "Home"; int n = 0; FILE *f = fopen("house.txt", "r"); if (!f) return no("500 Error", "there is no /data/house/house.txt"); head("application/json"); printf("{\"items\":[");
	while (fgets(l, sizeof l, f)) {
		char *k = trim(l), *a, *w; if (!*k || *k == '#') continue; if (!strcmp(k, "lookout")) { places(&n); continue; }
		a = k + strcspn(k, " \t"); if (!*a) continue; *a++ = 0; a = trim(a); if (!strcmp(k, "title")) { strncpy(title, a, 79); continue; }
		if (!strcmp(k, "part")) { printf("%s[\"part\",", n++ ? "," : ""); quoted(a, 80); putchar(']'); continue; }
		if (!(w = strchr(a, '='))) continue; *w++ = 0; a = trim(a); w = trim(w); if (strcmp(k, "link") && strcmp(k, "value") && strcmp(k, "graph")) continue;
		printf("%s[\"%s\",", n++ ? "," : "", k); quoted(a, 80); putchar(','); if (*k == 'v') value(w); else quoted(w, 400); putchar(']');
	}
	fclose(f); printf("],\"title\":"); quoted(title, 80); puts("}"); return 0;
}
int main(int c, char **v)
{
	const char *how = getenv("REQUEST_METHOD"); struct stat st;
	if (!how) {
		if (c > 1 && !strcmp(v[1], "on")) { if (page_on("house", c > 2 ? v[2] : NULL, 0)) return 1; if (stat("house.txt", &st)) system("cp /usr/local/share/house/house.txt .; chmod 644 house.txt; echo 'house edit changes what stands on it'"); return 0; }
		if (c > 1 && !strcmp(v[1], "edit")) return system("${EDITOR:-nano} /data/house/house.txt"); if (c > 1 && !strcmp(v[1], "off")) return page_off("house");
		fprintf(stderr, "usage: house on [PASSWORD] | edit | off\n"); return 2;
	}
	if (chdir("/data/house")) return no("500 Error", "house on makes this page"); if (strcmp(how, "POST")) return no("405 Not so", "the page asks with POST"); return allowed() ? look() : 0;
}
