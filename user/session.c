/* session: a shell, or a program, that goes on when the connection is gone, and the way back to it. screen and tmux
 * are other names for it. For each one a small server without a terminal holds the near end of a pseudo terminal,
 * keeps the last 3 KB that were printed, and listens at a named pipe. Who looks at it brings a pipe for the way back. */
#include "pico.h"
#define KEEP 3072
struct sv { char ring[KEEP]; char out[512]; u32 n; int in, tty, to, pid; u32 k, at; u64 last; u8 alt; u16 size[4]; };	/* k, at: bytes in out, and how many of them have gone */
static char *spot(char *b, const char *name)	/* /tmp/.session-UID/NAME; b has 48 bytes */
{
	char *q; u32 u = sys(201); memcpy(b, "/tmp/.session-", 14); q = b + 14; { char d[12]; int k = 12; do d[--k] = '0' + u % 10; while (u /= 10); memcpy(q, d + k, 12 - k); q += 12 - k; } if (name) { *q++ = '/'; memcpy(q, name, strlen(name) + 1); } else *q = 0; return b;
}
static void number(char *b, u32 v) { char d[12]; int k = 12; do d[--k] = '0' + v % 10; while (v /= 10); memcpy(b, d + k, 12 - k); b[12 - k] = 0; }
static int pair(char *slave) { int i, fd = -2; char m[] = "/dev/ptyp0"; for (i = 0; i < 4; i++) { m[9] = '0' + i; if ((fd = sys(NR_open, m, 2 | 02004000, 0)) >= 0) { memcpy(slave, m, 11); slave[5] = 't'; break; } }
#ifdef ONPC
	if (fd < 0) { int z = 0, k; if ((fd = sys(NR_open, "/dev/ptmx", 2 | 02004000, 0)) < 0) return fd; sys(NR_ioctl, fd, 0x40045431, &z); sys(NR_ioctl, fd, 0x80045430, &k); memcpy(slave, "/dev/pts/", 9); number(slave + 9, k); }
#endif
	return fd; }
/* ---- the server ---- */
static void left(struct sv *s, const char *path) { if (s->to >= 0) sys(NR_close, s->to); s->to = -1; s->k = s->at = 0; sys(NR_chmod, path, 0600); }	/* 0700: somebody is looking */
static void printed(struct sv *s, const char *b, u32 n)
{
	u32 i; if (s->n + n > KEEP) { u32 cut = s->n + n - KEEP; if (cut < 256) cut = 256; if (cut > s->n) cut = s->n; memmove(s->ring, s->ring + cut, s->n - cut); s->n -= cut; } memcpy(s->ring + s->n, b, n); s->n += n;
	for (i = 0; i < n; i++) { s->last = (s->last << 8 | (u8)b[i]) & ((1ull << 48) - 1); if (s->last == 0x3f3130343968ull) s->alt = 1; else if (s->last == 0x3f313034396cull) s->alt = 0, s->n = 0; }	/* ?1049h ?1049l: the second screen of an editor */
}
static int all(int fd, const char *b, u32 n) { int t = 0; while (n && t < 300) { long r = sys(NR_write, fd, b, n); if (r > 0) b += r, n -= r, t = 0; else if (r == -11 || r == -4) nap(5), t++; else return -1; } return 0; }
static int serve(const char *name, const char *cmd)
{
	char path[48], slave[24], b[260]; const char *a[] = { cmd ? "sh" : "-sh", cmd ? "-c" : NULL, cmd, NULL }; u32 have = 0, later = 0, i; long r; int st, over = 0; struct sv *s = (struct sv *)sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0); u32 pipe[2] = { 1 << 12, 0 };
	struct { int fd; short ev, re; } p[3]; if (BADPTR(s)) return 1; spot(path, name); sys(NR_unlink, path); s->to = -1; sys(NR_sigprocmask, 0, pipe, 0, 8);
	if ((r = sys(14, path, 0010600, 0)) < 0 || (s->in = sys(NR_open, path, 2 | 02004000, 0)) < 0 || (s->tty = pair(slave)) < 0) { sys(NR_unlink, path); return 1; }
	sys(221, s->in, 1031, 4096); s->size[0] = 24; s->size[1] = 80; sys(NR_ioctl, s->tty, 0x5414, s->size);
	if (!(s->pid = vfork())) { int t; u32 none[2] = { 0, 0 }; sys(NR_sigprocmask, 2, none, 0, 8); sys(NR_setsid); if ((t = sys(NR_open, slave, 2, 0)) < 0) sys(NR_exit, 126); sys(NR_ioctl, t, 0x540e, 0); for (i = 0; i < 3; i++) sys(NR_dup2, t, i); if (t > 2) sys(NR_close, t); sys(NR_execve, "/bin/sh", a, environ); sys(NR_exit, 127); }
	for (;;) {
		p[0].fd = s->in; p[0].ev = 1; p[1].fd = s->k ? -1 : s->tty; p[1].ev = 1; p[2].fd = s->to; p[2].ev = s->k ? 4 : 0; p[0].re = p[1].re = p[2].re = 0;
		r = sys(NR_poll, p, 3, later ? 600 : -1);
		if (!r && later) { later = 0; sys(NR_ioctl, s->tty, 0x5414, s->size); continue; }	/* the right size again: editors draw anew */
		if (p[2].re & 24) left(s, path);	/* the connection is gone */
		else if (s->k && p[2].re & 4) { r = sys(NR_write, s->to, s->out + s->at, s->k - s->at); if (r > 0) s->at += r; else if (r != -11) left(s, path); if (s->at == s->k) s->k = s->at = 0; }
		if (p[1].re) {
			if ((r = sys(NR_read, s->tty, s->out, sizeof s->out)) > 0) { printed(s, s->out, r); if (s->to >= 0) s->k = r, s->at = 0; }
			else if (r != -11 && r != -4) { over = 1; break; }
		}
		if (!p[0].re || (r = sys(NR_read, s->in, b + have, sizeof b - have)) <= 0) continue;
		for (have += r; have > 1 && have >= 2u + (u8)b[1]; ) {
			u32 l = (u8)b[1]; char *d = b + 2; u16 ws[4] = { 0 };
			if (b[0] == 'k') all(s->tty, d, l);
			if (b[0] == 'a' || b[0] == 'w') { memcpy(s->size, d, 4); memcpy(ws, d, 4); }
			if (b[0] == 'a') {
				char way[48]; left(s, path); d[l - 1] = 0; spot(way, d + 4); s->to = sys(NR_open, way, 1 | 02004000, 0); sys(NR_unlink, way); if (s->to >= 0) sys(221, s->to, 1031, 4096), sys(NR_chmod, path, 0700);
				if (s->alt) { all(s->to, "\033[?1049h", 8); if (ws[0] > 5) ws[0]--; later = 1; }
				else { for (i = 0; s->n >= KEEP - 520 && i < s->n && s->ring[i] != '\n'; i++) ; if (i < s->n) all(s->to, s->ring + i, s->n - i); }
			}
			if (b[0] == 'a' || b[0] == 'w') sys(NR_ioctl, s->tty, 0x5414, ws);
			if (b[0] == 'd') left(s, path);
			if (b[0] == 'q') { sys(NR_kill, -s->pid, 1); sys(NR_kill, -s->pid, 18); over = 1; }
			have -= 2 + l; memmove(b, b + 2 + l, have);
		}
		if (over) break;
	}
	{ char e[NAMELEN] = ""; while (nextname("/proc", NULL, e, e) > 0) if (*e >= '1' && *e <= '9' && sys(147, num(e, NULL)) == s->pid) { int q = num(e, NULL); sys(NR_kill, q, 1); sys(NR_kill, q, 18); } }	/* as when a connection ends: what was started in it hears of it, unless nohup */
	sys(NR_unlink, path); sys(NR_close, s->tty); for (i = 0; i < 40 && !sys(NR_wait4, s->pid, &st, 1, 0); i++) nap(25); if (i == 40) sys(NR_kill, -s->pid, 9); return 0;
}
/* ---- who looks at it ---- */
static int door(const char *name) { char b[48]; int fd = sys(NR_open, spot(b, name), 1 | 02004000, 0); if (fd >= 0) sys(221, fd, 4, 1); return fd; }	/* fails when no server is behind it; from then on it waits */
static void tell(int fd, int kind, const void *d, u32 n) { char b[256]; b[0] = kind; b[1] = n; memcpy(b + 2, d, n); sys(NR_write, fd, b, n + 2); }
static void measure(u16 *w) { u16 s[4] = { 0 }; sys(NR_ioctl, 0, 0x5413, s); w[0] = s[0] ? s[0] : 24; w[1] = s[1] ? s[1] : 80; }
static int look(const char *name, int lead)	/* until the session ends or Ctrl-A d */
{
	char mine[48], b[512], id[14] = "."; int fd = door(name), in, held = 0, gone = 0, i, n; struct termios was, raw; u16 now[2], w[2]; u32 none[2] = { 1 << 12, 0 }; long r; struct { int fd; short ev, re; } p[2];
	if (fd < 0) return bad("there is no such session; session ls lists them"); if (!term(0, &was)) return bad("this needs a terminal: ssh -t");
	if (env("SESSION")) return bad("you are in a session already; Ctrl-A d leaves it"); sys(NR_sigprocmask, 0, none, 0, 8);
	number(id + 1, sys(NR_getpid)); spot(mine, id); sys(NR_unlink, mine); if ((r = sys(14, mine, 0010600, 0)) < 0 || (in = sys(NR_open, mine, 02004000, 0)) < 0) return fail(mine, r < 0 ? r : in);
	raw = was; raw.i = raw.o = raw.l = 0; raw.cc[6] = 1; raw.cc[5] = 0; sys(NR_ioctl, 0, 0x5402, &raw); ps("\033[H\033[2J"); flush();
	measure(now); memcpy(b, now, 4); memcpy(b + 4, id, strlen(id) + 1); tell(fd, 'a', b, 5 + strlen(id));
	for (;;) {
		p[0].fd = 0; p[1].fd = in; p[0].ev = p[1].ev = 1; p[0].re = p[1].re = 0; r = sys(NR_poll, p, 2, 1000); if (r < 0 && r != -4) break;
		measure(w); if (w[0] != now[0] || w[1] != now[1]) memcpy(now, w, 4), tell(fd, 'w', now, 4);
		if (p[1].re & 1) { if ((r = sys(NR_read, in, b, sizeof b)) > 0) { if (sys(NR_write, 1, b, r) < 0) break; } }
		else if (p[1].re) { gone = 1; break; }
		if (!p[0].re) continue;
		if ((r = sys(NR_read, 0, b + 256, 100)) <= 0) break;
		for (i = n = 0; i < r; i++) { int c = b[256 + i]; if (held) { held = 0; if (c == 'd' || c == 4) { gone = 2; break; } b[n++] = lead; if (c != lead && (c != 'a' || lead != 1)) b[n++] = c; } else if (c == lead) held = 1; else b[n++] = c; }
		if (n) tell(fd, 'k', b, n); if (gone) break;
	}
	sys(NR_unlink, mine); sys(NR_close, in); if (gone == 1) nap(60); sys(NR_ioctl, 0, 0x5402, &was);
	ps("\033[?1049l\033[?1000l\033[?1002l\033[?1006l\033[?2004l\033[?25h\033[0m\r\n");
	if (gone == 1) { sys(NR_close, fd); fd = door(name); pf(fd < 0 ? "[session %s has ended]\n" : "[another terminal has taken over session %s]\n", name); } else pf("[session %s goes on; session %s brings it back]\n", name, name);
	return 0;
}
/* The servers are found among the programs: "session --serve NAME COMMAND" */
static int find(const char *name, char *first, int show)	/* first: gets the name of one that nobody looks at */
{
	char e[NAMELEN] = "", f[NAMELEN + 16], b[200], *n, *q; struct stat64 st; int hits = 0; long r; u32 i;
	while (nextname("/proc", NULL, e, e) > 0) {
		if (*e < '1' || *e > '9') continue;
		memcpy(f, "/proc/", 6); i = strlen(e); memcpy(f + 6, e, i); memcpy(f + 6 + i, "/cmdline", 9); if ((r = load(f, b, sizeof b)) < 18 || strcmp(b, "session") || strcmp(b + 8, "--serve")) continue;
		f[6 + i] = 0; if (sys(NR_stat64, f, &st) < 0 || st.uid != (u32)sys(201)) continue;
		n = b + 16; if (name && strcmp(n, name)) continue; hits++; q = n + strlen(n) + 1; if (q >= b + r) q = "a shell";
		if (sys(NR_stat64, spot(f, n), &st) < 0) st.mode = 0; if (show) pf("%-16s %-9s %s\n", n, st.mode & 0100 ? "in use" : "waiting", q); if (first && !*first && !(st.mode & 0100)) memcpy(first, n, strlen(n) + 1);
	}
	return hits;
}
static int make(const char *name, char **w, int c)	/* starts the server, and waits until it listens */
{
	char dir[48], who[40] = "SESSION=", *cmd = scratch; const char *a[] = { "session", "--serve", name, c ? cmd : NULL, NULL }, *e[24]; u32 n = 0, i, k; struct stat64 st; int pid, fd; long r;
	for (i = 0; name[i]; i++) if (!((name[i] | 32) >= 'a' && (name[i] | 32) <= 'z') && !(name[i] >= '0' && name[i] <= '9') && !strchr("-_.", name[i])) break; if (!i || i > 15 || name[i] || *name == '.') return bad("a name has 1 to 15 letters, digits, - _ or .");
	if (load("/proc/meminfo", cmd, 400) > 0) { const char *m = strstr(cmd, "MemAvailable:"); if (m) { for (m += 13; *m == ' '; m++) ; if (num(m, NULL) < 90) return bad("not enough memory for one more: it takes 40 to 60 KB");	/* and what is left must do for commands */ } }
	if ((fd = pair(dir)) < 0) return bad("no terminal is free: there are four, for the sessions and the desktop"); sys(NR_close, fd);
	sys(NR_mkdir, spot(dir, NULL), 0700); if (sys(NR_lstat64, dir, &st) < 0 || !ISDIR(st.mode) || st.uid != (u32)sys(201) || st.mode & 077) return bad("/tmp/.session-.. belongs to somebody else");
	for (i = 0; i < (u32)c; i++) { k = strlen(w[i]); if (n + k > 700) return bad("the command is too long"); memcpy(cmd + n, w[i], k); n += k; cmd[n++] = ' '; } if (n) cmd[n - 1] = 0;
	memcpy(who + 8, name, strlen(name) + 1); for (i = k = 0; environ[i] && k < 22; i++) if (strncmp(environ[i], "SESSION=", 8) && strncmp(environ[i], "DESKTOP", 7)) e[k++] = environ[i]; e[k++] = who; e[k] = NULL; flush();
	if (!(pid = vfork())) { int z; sys(NR_setsid); z = sys(NR_open, "/dev/null", 2, 0); for (i = 0; i < 3; i++) sys(NR_dup2, z, i); if (z > 2) sys(NR_close, z); sys(NR_execve, "/bin/session", a, e); sys(NR_exit, 127); }
	if (pid < 0) return fail("session", pid); for (i = 0; i < 100; i++) { if ((fd = door(name)) >= 0) { sys(NR_close, fd); return 0; } if ((r = sys(NR_wait4, pid, &fd, 1, 0))) break; nap(20); } return bad("it did not start: not enough memory?");
}
int session_main(int c, char **v)
{
	const char *name = NULL, *verb = "go", *k; char first[NAMELEN] = ""; int i = 1, away = 0, lead = me[0] == 't' ? 2 : 1, fd;
	if (c > 2 && !strcmp(v[1], "--serve")) return serve(v[2], c > 3 ? v[3] : NULL);
	if (me[0] == 's' && me[1] == 'c') {	/* screen */
		verb = "new"; for (; i < c && v[i][0] == '-'; i++) {
			k = v[i] + 1; if (*k == 'l') verb = "ls"; else if (*k == 'S' && i + 1 < c) name = v[++i]; else if (!strcmp(k, "dm")) away = 1; else if (*k == 'X') verb = "kill", i++;
			else if (*k == 'r' || *k == 'x' || *k == 'R' || *k == 'd') { verb = k[0] == 'd' && !k[1] && !name && i + 1 >= c ? "leave" : strchr(k, 'R') ? "go" : "back"; if (i + 1 < c && v[i + 1][0] != '-') name = v[++i]; } else return usage();
		}
	} else if (me[0] == 't') {		/* tmux */
		verb = "new"; if (i < c && v[i][0] != '-') { k = v[i++]; verb = k[0] == 'a' ? "back" : k[0] == 'l' ? "ls" : k[0] == 'k' ? "kill" : k[0] == 'd' ? "leave" : k[0] == 'n' ? "new" : NULL; if (!verb) return usage(); }
		for (; i < c && v[i][0] == '-'; i++) if (v[i][1] == 'd') away = 1; else if (strchr("st", v[i][1]) && i + 1 < c) name = v[++i]; else if (v[i][1] != 'A') return usage();
	} else {
		if (i < c && !strcmp(v[i], "-d")) away = 1, i++;
		if (i < c && (!strcmp(v[i], "ls") || !strcmp(v[i], "list"))) verb = "ls", i++; else if (i + 1 < c && (!strcmp(v[i], "kill") || !strcmp(v[i], "leave"))) verb = v[i++];
		if (i < c) name = v[i++]; if (name && *name == '-') return usage();
	}
	if (!strcmp(verb, "ls")) { if (!find(NULL, NULL, 1)) ps("no sessions: session begins one, Ctrl-A d leaves it\n"); return 0; }
	if (!strcmp(verb, "kill") || !strcmp(verb, "leave")) { if (!name && !(name = env("SESSION"))) { find(NULL, first, 0); name = first; } if (!*name || (fd = door(name)) < 0) return bad("there is no such session; session ls lists them"); tell(fd, verb[0] == 'k' ? 'q' : 'd', "", 0); if (verb[0] == 'k') for (i = 0; i < 60 && find(name, NULL, 0); i++) nap(25); return 0; }
	if (!away && !term(0, NULL)) return bad("this needs a terminal: ssh -t; or begin it with -d");
	if (!away && env("SESSION")) return bad("you are in a session already; Ctrl-A d leaves it");
	if (!name) {
		if (strcmp(verb, "new")) { find(NULL, first, 0); if (*first) return look(first, lead); if (!strcmp(verb, "back")) return bad("no session waits; session ls lists them"); }
		for (name = "main", fd = 2; find(name, NULL, 0); name = first) number(first, fd++);
	} else if (find(name, NULL, 0)) { if (!strcmp(verb, "new") || away) return bad("there is a session with this name already"); if (i < c) return bad("this session runs already; without a command you go back to it"); return look(name, lead); }
	else if (!strcmp(verb, "back")) return bad("there is no such session; session ls lists them");
	if (make(name, v + i, c - i)) return 1; if (!away) return look(name, lead); pf("session %s has begun; session %s shows it\n", name, name); return 0;
}
