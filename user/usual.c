/* Commands that people type every day elsewhere, in a few lines each */
#include "pico.h"
#define b_ scratch
static int by(char *const *a) { flush(); return fail(a[0], sys(NR_execve, whereis(a[0], scratch + 1700), a, environ)), 127; }	/* this program becomes another one */
static const char *looks(const char *f)	/* what is in a file, from its first 512 bytes */
{
	static const struct { u8 at, n; char m[9], t[31]; } k[] = { { 0, 4, "bFLT", "program for this board" }, { 0, 4, "\177ELF", "ELF program or object" }, { 0, 2, "\037\213", "gzip compressed data" }, { 0, 4, "PK\3\4", "Zip archive" }, { 0, 4, "\211PNG", "PNG picture" }, { 0, 3, "\377\330\377", "JPEG picture" }, { 0, 4, "GIF8", "GIF picture" }, { 0, 2, "P5", "PGM picture, grey" }, { 0, 2, "P6", "PPM picture, colours" }, { 0, 4, "%PDF", "PDF document" }, { 0, 8, "PICOUP01", "new version of PicoLinux" }, { 0, 4, "RIFF", "RIFF data (WAV, WebP)" }, { 0, 4, "UF2\n", "UF2 firmware image" }, { 4, 4, "ftyp", "MP4 or HEIC media" } };
	struct stat64 st; long n, i; int fd, high = 0; if (sys(NR_lstat64, f, &st) < 0) return NULL;
	if (ISDIR(st.mode)) return "directory"; if (ISLNK(st.mode)) return "symbolic link"; if (ISCHR(st.mode)) return "character device"; if (!ISREG(st.mode)) return "named pipe"; if (!st.size) return "empty";
	if ((fd = sys(NR_open, f, 0, 0)) < 0) return "not readable"; n = sys(NR_read, fd, b_, 512); sys(NR_close, fd); if (n <= 0) return "not readable"; b_[n] = 0;
	for (i = 0; i < (long)(sizeof k / sizeof *k); i++) if (n >= k[i].at + k[i].n && !memcmp(b_ + k[i].at, k[i].m, k[i].n)) return k[i].t;
	if (n > 262 && !memcmp(b_ + 257, "ustar", 5)) return "tar archive";
	for (i = 0; i < n; i++) { u8 c = b_[i]; if (c >= 128) high = 1; else if (c < 32 && c != '\n' && c != '\r' && c != '\t' && c != 27) return "data"; }
	if (b_[0] == '#' && b_[1] == '!') return strstr(b_, "lyne") ? "PicoLyne program, text" : "shell script, text";
	for (i = 0; b_[i] && b_[i] <= ' '; i++) ; if (b_[i] == '<') return "HTML or XML text"; if (b_[i] == '{' || b_[i] == '[') return "JSON text, probably"; return high ? "UTF-8 text" : "ASCII text";
}
int file_main(int c, char **v)
{
	u32 brief = opts(&c, &v, "b", NULL); int i, r = 0; const char *s; if (!c) return usage();
	for (i = 0; i < c; i++) { if (!(s = looks(v[i]))) { r = fail(v[i], 2); continue; } if (!brief) pf("%s: ", v[i]); ps(s); if (!strcmp(s, "symbolic link")) { long n = sys(NR_readlink, v[i], b_, 200); if (n > 0) b_[n] = 0, pf(" to %s", b_); } pc('\n'); } return r;
}
int nice_main(int c, char **v)
{ int n = 10; if (c > 1 && v[1][0] == '-') { const char *s = v[1] + 1; if (*s == 'n') s++; if (!*s && c > 2) s = v[2], v++, c--; n = *s == '-' ? -(int)num(s + 1, NULL) : (int)num(s, NULL); v++; c--; } if (c < 2) return usage(); sys(34, n); return by(v + 1); }
int hostnamectl_main(int c, char **v)
{
	char (*u)[65] = (void *)scratch; if (c > 2 && strstr(v[1], "hostname")) { char *a[] = { "hostname", v[2], NULL }; return by(a); } if (c > 1 && strcmp(v[1], "status")) return usage();
	sys(NR_uname, u); pf(" Static hostname: %s\n         Chassis: a small board\nOperating System: PicoLinux " VERSION "\n          Kernel: Linux %s\n    Architecture: %s\n  Hardware Model: Raspberry Pi Pico 2 W\n", u[1], u[2], u[4]); return 0;
}
int lsb_main(int c, char **v)
{ const char *k = c > 1 ? v[1] : "-a"; int brief = strchr(k, 's') != NULL; if (strchr(k, 'a') || strchr(k, 'i')) pf("%s%s\n", brief ? "" : "Distributor ID:\t", "PicoLinux"); if (strchr(k, 'a') || strchr(k, 'd')) pf("%sPicoLinux " VERSION "\n", brief ? "" : "Description:\t"); if (strchr(k, 'a') || strchr(k, 'r')) pf("%s" VERSION "\n", brief ? "" : "Release:\t"); return 0; }
int journalctl_main(int c, char **v)	/* the log is what dmesg shows */
{
	const char *a[2] = { NULL, NULL }; u32 f = opts(&c, &v, "fn:u:exbkr", a), n = a[0] ? num(a[0], NULL) : 0; char *s = scratch + 1000, *w[] = { "sh", "-c", s, NULL }; const char *q;
	#define ADD(x) for (q = x; *q; ) *s++ = *q++
	if (a[1] && (strlen(a[1]) > 40 || strchr(a[1], '\''))) return usage();
	ADD(f & 1 ? "dmesg -w" : "dmesg"); if (a[1]) { ADD(" | grep -F '"); ADD(a[1]); ADD("'"); } if (n && !(f & 1)) { char d[12]; int k = 12; d[--k] = 0; do d[--k] = '0' + n % 10; while (n /= 10); ADD(" | tail -n "); ADD(d + k); } if (f & 128) { ADD(" | tac"); } *s = 0; return by(w);
}
int gcc_main(int c, char **v)	/* cc without the options that mean nothing to it */
{ int i, n = 1; v[0] = "cc"; for (i = 1; i < c; i++) if (!strcmp(v[i], "-g") || !strncmp(v[i], "-W", 2) || !strncmp(v[i], "-O", 2) || !strncmp(v[i], "-std", 4) || !strncmp(v[i], "-l", 2) || !strncmp(v[i], "-f", 2) || !strncmp(v[i], "-m", 2)) ; else v[n++] = v[i]; v[n] = NULL; return n < 2 ? usage() : by(v); }
int whatis_main(int c, char **v)
{ int i, r = 0; if (c < 2) return usage(); for (i = 1; i < c; i++) { const struct applet *a = command(v[i]); const char *w; if (!a || v[i][0] == 2) { pf("%s: nothing appropriate.\n", v[i]); r = 16; } else helptext(a, &w), pf("%s - %s\n", v[i], w); } return r; }
int copyid_main(int c, char **v)	/* ssh-copy-id [USER@]HOST: from now on this board gets in there with its key */
{
	char *a[8], *w[] = { "ssh-keygen", NULL }; int n = 0, i, fd; if (c < 2) return usage();
	if ((fd = sys(NR_open, "/root/.ssh/id_ed25519.pub", 0, 0)) < 0) { run(w); if ((fd = sys(NR_open, "/root/.ssh/id_ed25519.pub", 0, 0)) < 0) return bad("there is no key: ssh-keygen makes one"); }
	a[n++] = "ssh"; a[n++] = "-T"; for (i = 1; i < c && n < 6; i++) a[n++] = v[i]; a[n++] = "umask 077; mkdir -p .ssh && cat >> .ssh/authorized_keys"; a[n] = NULL; sys(NR_dup2, fd, 0); return by(a);
}
/* bc and calc: awk does the arithmetic, a line at a time */
int bc_main(int c, char **v)
{
	char *const s = scratch, *a[] = { "awk", s + 600, NULL }; int tty, i, ret = 0, places = -1; u32 n = 0; char k; while (c > 1 && v[1][0] == '-' && v[1][1] && strchr("lqs", v[1][1])) v++, c--; tty = c < 2 && term(0, NULL);
	if (c > 1) { for (i = 1; i < c; i++) { u32 l = strlen(v[i]); if (n + l > 400) return bad("too long"); memcpy(s + n, v[i], l); n += l; s[n++] = ' '; } s[n] = 0; goto once; }
	for (;;) {
		if (tty) ps("> "), flush(); n = 0; while ((i = sys(NR_read, 0, &k, 1)) == 1 && k != '\n' && k != ';') if (n < 400) s[n++] = k; s[n] = 0; if (!n && i != 1) return ret;
		if (!strncmp(s, "quit", 4)) return ret; if (!strncmp(s, "scale", 5)) { const char *q = strchr(s, '='); if (q) { for (q++; *q == ' '; q++) ; places = num(q, NULL); } continue; }
once:		for (i = 0; s[i]; i++) if (!((s[i] >= '0' && s[i] <= '9') || ((s[i] | 32) >= 'a' && (s[i] | 32) <= 'z') || strchr(" \t.+-*/%^()<>=!,&|?:", s[i]))) return bad("this is for numbers: 2 * (3 + 4), sqrt(2), 2^10"); for (i = 0; s[i] == ' ' || s[i] == '\t'; i++) ; if (!s[i]) { if (c > 1) return ret; continue; }
		{ char *o = s + 600; const char *q;
		#define PUT_(x) for (q = x; *q; ) *o++ = *q++
		PUT_("BEGIN { printf \"%."); if (places >= 0 && places < 8) *o++ = '0' + places, *o++ = 'f'; else { PUT_("7g"); } PUT_("\\n\", ("); PUT_(s); PUT_(") }"); *o = 0; }
		if (run(a)) ret = 1; if (c > 1) return ret;
	}
}
