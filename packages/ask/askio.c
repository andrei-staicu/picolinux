/* askio: what the shell of ask cannot do. A talk is a file: lines "user TEXT" and "assistant TEXT", with \n and \\ for what would end them.
 *   askio add WHO FILE < text     askio body MODEL FILE > request     askio read FILE < answer: prints it while it comes, and keeps it */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define KEEP 8000	/* so much of the talk goes along; what is older is left out */
static char line[6000], said[6001]; static int n;

static void quoted(const char *s) { for (; *s; s++) { unsigned char c = *s; if (c == '"' || c == '\\') printf("\\%c", c); else if (c < 32) printf("\\u%04x", c); else putchar(c); } }
static int add(const char *who, const char *file, const char *t) { FILE *f = fopen(file, "a"); if (!f) return 1; fprintf(f, "%s ", who); for (; *t; t++) if (*t == '\n') fputs("\\n", f); else if (*t == '\\') fputs("\\\\", f); else fputc(*t, f); fputc('\n', f); return fclose(f) != 0; }
static void plain(char *s) { char *o = s; for (; *s; s++) if (*s == '\\' && s[1]) { s++; *o++ = *s == 'n' ? '\n' : *s; } else *o++ = *s; *o = 0; }
static int body(const char *model, const char *file)
{
	FILE *f = fopen(file, "r"); long size; int any = 0, c; if (!f) return 1; fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, size > KEEP ? size - KEEP : 0, SEEK_SET); if (size > KEEP) while ((c = fgetc(f)) != '\n' && c != EOF) ;
	printf("{\"model\":\""); quoted(model); printf("\",\"stream\":true,\"messages\":[{\"role\":\"system\",\"content\":\"You are asked from a small terminal. Answer briefly, in plain text, in the language of the question.\"}");
	while (fgets(line, sizeof line, f)) { char *t = strchr(line, ' '); if (!t) continue; *t++ = 0; t[strcspn(t, "\n")] = 0; if (strcmp(line, "user") && strcmp(line, "assistant")) continue; plain(t); printf(",{\"role\":\"%s\",\"content\":\"", line); quoted(t); printf("\"}"); any = 1; } printf("]}"); fclose(f); return !any;
}
static void say(unsigned c)	/* a character; what could command the terminal is left out */
{
	char u[5]; int k = 0, i; if ((c < 32 && c != '\n' && c != '\t') || (c >= 127 && c < 160)) return;
	if (c < 128) u[k++] = c; else if (c < 2048) u[k++] = 192 | c >> 6, u[k++] = 128 | (c & 63); else if (c < 65536) u[k++] = 224 | c >> 12, u[k++] = 128 | (c >> 6 & 63), u[k++] = 128 | (c & 63); else u[k++] = 240 | c >> 18, u[k++] = 128 | (c >> 12 & 63), u[k++] = 128 | (c >> 6 & 63), u[k++] = 128 | (c & 63);
	fwrite(u, 1, k, stdout); for (i = 0; i < k && n + k - i < (int)sizeof said; i++) said[n++] = u[i];
}
static unsigned hex(const char *s) { unsigned v = 0; int i; for (i = 0; i < 4; i++) { int c = s[i] | 32; if (!((s[i] >= '0' && s[i] <= '9') || (c >= 'a' && c <= 'f'))) return 0xfffd; v = v * 16 + (s[i] <= '9' ? s[i] - '0' : c - 'a' + 10); } return v; }
static int value(const char *s, int print)	/* s stands behind the key: a text in quotes is said */
{
	while (*s == ' ' || *s == ':') s++; if (*s++ != '"') return 0;
	for (; *s && *s != '"'; s++) {
		unsigned c = (unsigned char)*s; if (c == '\\') { c = *++s; if (!c) break; if (c == 'n') c = '\n'; else if (c == 't') c = '\t'; else if (c == 'r' || c == 'b' || c == 'f') continue; else if (c == 'u') { c = hex(s + 1); if (c == 0xfffd && strlen(s) < 5) break; s += 4; if (c >> 10 == 54 && s[1] == '\\' && s[2] == 'u') { unsigned d = hex(s + 3); if (d >> 10 == 55) c = 0x10000 + ((c & 1023) << 10 | (d & 1023)), s += 6; } if (c >> 11 == 27) c = 0xfffd; } }
		else if (c >= 0xc0) { int k = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1; c &= 0x3f >> k; while (k-- && (s[1] & 0xc0) == 0x80) c = c << 6 | (*++s & 63); } else if (c >= 0x80) continue;
		if (print) say(c);
	}
	return 1;
}
static const char *key(const char *s, const char *k)	/* behind "k" outside of other texts, or NULL */
{ int l = strlen(k); for (; *s; s++) if (*s == '"') { const char *b = ++s, *e; while (*s && *s != '"') { if (*s == '\\' && s[1]) s++; s++; } if (!*s) return NULL; for (e = s + 1; *e == ' '; e++) ; if (*e == ':' && s - b == l && !strncmp(b, k, l)) return e; } return NULL; }
static int trouble(const char *t)	/* what came instead of an answer */
{
	const char *m = key(t, "message"), *e = key(t, "error"), *p; int k; fflush(stdout); n = 0;
	if (!m && !e) { printf("ask: this is no answer of a model: "); for (p = t, k = 0; *p && k < 70; p++) if (*p != '\n') say((unsigned char)*p < 128 ? *p : '?'), k++; putchar('\n'); return 1; }
	printf("ask: "); if (!(m && value(m, 1)) && !(e && value(e, 1))) printf("the server says that something is wrong"); putchar('\n'); return 1;
}
static int answer(const char *file)
{
	static char rest[1500]; int any = 0, over = 0, wrong = 0; const char *p;
	while (!over && !wrong && fgets(line, sizeof line, stdin)) {
		if (!strchr(line, '\n') && strlen(line) == sizeof line - 1) { int c; while ((c = getchar()) != '\n' && c != EOF) ; if (!strncmp(line, "data:", 5)) continue; }	/* longer than any piece of an answer */
		if (strncmp(line, "data:", 5)) { if (strncmp(line, "event:", 6) && line[0] != ':' && line[0] != '\r' && line[0] != '\n' && strlen(rest) + strlen(line) < sizeof rest) strcat(rest, line); continue; }
		p = line + 5; while (*p == ' ') p++; if (!strncmp(p, "[DONE]", 6)) over = 1; else if (key(p, "error")) { if (any && n && said[n - 1] != '\n') putchar('\n'); wrong = trouble(p); } else if ((p = key(p, "delta")) && (p = key(p, "content"))) any |= value(p, 1), fflush(stdout);
	}
	if (any && !wrong && n && said[n - 1] != '\n') putchar('\n'); said[n] = 0; if (any && !wrong) add("assistant", file, said);
	if (!any && !wrong && !over && rest[0]) wrong = trouble(rest); fflush(stdout);
	if (!any && !wrong) fprintf(stderr, over ? "ask: the answer is empty\n" : "ask: no answer came\n"); else if (any && !over && !wrong) fprintf(stderr, "ask: the answer broke off\n"); return wrong || !over || !any;
}
int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "add")) { int k = fread(said, 1, sizeof said - 1, stdin); while (k > 0 && said[k - 1] == '\n') k--; while (k > 0 && k == (int)sizeof said - 1 && (said[k - 1] & 0xc0) == 0x80) k--; said[k > 0 ? k : 0] = 0; if (k <= 0) { fprintf(stderr, "ask: there is no question\n"); return 1; } return add(argv[2], argv[3], said); }
	if (argc == 4 && !strcmp(argv[1], "body")) return body(argv[2], argv[3]); if (argc == 3 && !strcmp(argv[1], "read")) return answer(argv[2]); return 1;
}
