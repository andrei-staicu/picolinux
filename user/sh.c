/* PicoLinux shell. No fork() without an MMU, so everything runs through vfork+exec
 * and compound commands are interpreted by re-walking the source text. */
#include "pico.h"
#define NARG 64
#define NENV 16
struct termios { u32 i, o, c, l; u8 line, cc[19]; };
static struct termios cooked;
#define LINE 768u
#define line scratch
#define arena (scratch + LINE)
#define hist ((char (*)[96])(scratch + 2 * LINE))
char scratch[2 * LINE + 4 * 96];
static char envbuf[384], *env[NENV + 1];
static int cmode, status, intr, interactive, tty, nhist, exiting, lastbg;
static const char *p;			/* parse position */
static int more;			/* input ended inside a construct */
static char **pos; static int npos;	/* $0.. $9 */

static int source(const char *f);
/* ---- variables (all exported) ---- */
static char *getvar(const char *n, u32 l)
{ int i; for (i = 0; env[i]; i++) if (!strncmp(env[i], n, l) && env[i][l] == '=') return env[i] + l + 1; return NULL; }
static void setvar(const char *kv)	/* NAME=VALUE; rebuilds the packed buffer */
{
	char *eq = strchr(kv, '='), *q = envbuf; u32 l = eq ? eq - kv : strlen(kv); int i, n = 0;
	for (i = 0; env[i]; i++) {
		u32 len = strlen(env[i]) + 1; char *e = env[i];
		if (!strncmp(e, kv, l) && e[l] == '=') continue;
		memmove(q, e, len); env[n++] = q; q += len;
	}
	if (eq) {
		u32 len = strlen(kv) + 1;
		if (n < NENV && q + len <= envbuf + sizeof envbuf) { memcpy(q, kv, len); env[n++] = q; }
		else fail("set", 12);
	}
	env[n] = NULL;
}
static int isname(int c) { return (c | 32) >= 'a' && (c | 32) <= 'z' ? 1 : c == '_' || (c >= '0' && c <= '9'); }

/* ---- words ---- */
static char *ap;			/* arena pointer */
static char *aend; static int over;	/* where words are built ends here; something did not fit */
static void put(int c) { if (ap < aend - 1) *ap++ = c; else over = 1; }
static int split, skip, dry;		/* the word came from an unquoted $ and has blanks; only parsing */
static void subst(void);
static void dollar(void)
{
	char b[12], *s = NULL, *q = b + 11; u32 v = 0; const char *n;
	p++;
	if (*p == '?' || *p == '$' || *p == '#' || *p == '!') {
		v = *p == '!' ? (u32)lastbg : *p == '?' ? (u32)status : *p == '$' ? (u32)sys(NR_getpid) : (u32)(npos ? npos - 1 : 0); p++;
		*q = 0; do *--q = '0' + v % 10; while (v /= 10);
		s = q;
	} else if (*p >= '0' && *p <= '9') { if (*p - '0' < npos) s = pos[*p - '0']; p++; }
	else if (*p == '{') { for (n = ++p; isname(*p); p++) ; s = getvar(n, p - n); if (*p == '}') p++; }
	else if (isname(*p)) { for (n = p; isname(*p); p++) ; s = getvar(n, p - n); }
	else if (*p == '(') { subst(); return; }
	else { put('$'); return; }
	if (s) for (; *s; s++) { put(*s); if (*s == ' ' || *s == '\n' || *s == '\t') split = 1; }
}
static void blanks(void)
{
	for (;;) {
		if (*p == ' ' || *p == '\t' || *p == '\r') p++;
		else if (*p == '\\' && p[1] == '\n') p += 2;
		else if (*p == '#') while (*p && *p != '\n') p++;
		else return;
	}
}
static int glob;			/* the last word had an unquoted * or ? (kept as \1 and \2) */
static void plain(char *w) { for (; *w; w++) if (*w < 3) *w = "*?"[*w - 1]; }
/* Next blank-separated field of *s, cut out in place; NULL at the end. */
static char *field(char **s)
{
	char *f = *s, *e; while (*f == ' ' || *f == '\n' || *f == '\t') f++;
	if (!*f) return NULL;
	for (e = f; *e && *e != ' ' && *e != '\n' && *e != '\t'; e++) ;
	*s = *e ? e + 1 : e; *e = 0; return f;
}
/* The match after `prev` (the word itself first, when nothing fits) as a new word, or NULL. */
static char *expand(char *w, const char *prev)
{
	char name[NAMELEN] = "", dir[96], *s = w, *o = ap; const char *q; u32 n;
	for (q = w; *q; q++) if (*q == '/') s = (char *)q + 1;
	n = s - w; if (n >= sizeof dir) return NULL;
	memcpy(dir, w, n); dir[n] = 0;
	if (prev) { for (q = prev; *q; q++) if (*q == '/') prev = q + 1; memcpy(name, prev, strlen(prev) + 1); }
	if (nextname(n ? dir : ".", s, name, name) <= 0) {
		if (prev) return NULL;
		for (; *w; w++) put(*w == 1 ? '*' : *w == 2 ? '?' : *w);
	} else { for (q = dir; *q; q++) put(*q); for (q = name; *q; q++) put(*q); }
	put(0); return o;
}
static int isend(int c) { return !c || strchr(" \t\r\n;&|<>", c) != NULL; }
/* Reads one expanded word into the arena; NULL at an operator or the end. */
static char *word(void)
{
	char *w; int q = 0, sp = 0;
	blanks(); glob = 0;
	if (isend(*p)) return NULL;
	for (w = ap; *p && (q || !isend(*p)); ) {
		if (*p == '\'' && q != '"') { q = q ? 0 : '\''; p++; }
		else if (*p == '"' && q != '\'') { q = q ? 0 : '"'; p++; }
		else if (*p == '$' && q != '\'') { split = 0; dollar(); if (!q) sp |= split; }
		else if (*p == '\\' && q != '\'' && p[1]) { p++; put(*p++); }
		else if (!q && (*p == '*' || *p == '?')) { put(*p++ == '*' ? 1 : 2); glob = 1; }
		else put(*p++);
	}
	if (q) more = 1;
	put(0); split = sp;
	return w;
}
static int peek(const char *k) { u32 l = strlen(k); return !strncmp(p, k, l) && isend(p[l]); }
static int eat(const char *k) { blanks(); if (!peek(k)) return 0; p += strlen(k); return 1; }
static void space(void) { for (;;) { blanks(); if (*p == '\n' || *p == ';') p++; else return; } }

/* ---- running programs ---- */
static void on_tty(int raw)
{
	struct termios t = cooked;
	if (!tty) return;
	if (raw) t.l &= ~(1 | 2 | 8), t.i &= ~0x100;	/* no ISIG ICANON ECHO, keep CR as is */
	t.cc[6] = 1; t.cc[5] = 0;
	sys(NR_ioctl, 0, 0x5403, &t);
}
static void sigint(int ignore)
{ u32 sa[5] = { ignore }; sys(NR_sigaction, 2, sa, 0, 8); sys(NR_sigaction, 3, sa, 0, 8); }

struct cmd { char *argv[NARG + 1]; int argc; char *in, *out, *err; u8 append, eapp, dup; };	/* dup: 1 = 2>&1 after >FILE, 2 = 2>&1 before it, 3 = >&2 */

static const char *find(char *n, char *b)
{
	struct stat64 st; const char *d = getvar("PATH", 4); u32 l = strlen(n), k;
	if (strchr(n, '/')) return n;
	while (d && *d) {
		for (k = 0; d[k] && d[k] != ':'; k++) ;
		if (k + l + 2 < 96) { memcpy(b, d, k); b[k] = '/'; memcpy(b + k + 1, n, l + 1);
			if (!sys(NR_stat64, b, &st)) return b; }
		d += k + (d[k] == ':');
	}
	return NULL;
}
static void into(const char *f, int append, int to)
{
	int fd = sys(NR_open, f, 0101 | (append ? 02000 : 01000), 0644);
	if (fd < 0) fail(f, fd), sys(NR_exit, 1);
	sys(NR_dup2, fd, to); sys(NR_close, fd);
}
static int isout(void) { return *p == '>' || ((*p == '1' || *p == '2') && p[1] == '>'); }
static int spawn(struct cmd *c, int in, int out, int other, int bg, int last)
{
	char b[96]; const char *path = find(c->argv[0], b); int pid; volatile long err = 0;
	if (!path) { status = 127; return c->err || (c->dup && c->out) ? 0 : fail(c->argv[0], strchr(c->argv[0], '/') ? 2 : 127), -1; }
	flush();
	if (last || !(pid = vfork())) {
		int fd;
		if (bg) sys(NR_setpgid, 0, 0); 
		sigint(0);
		if (other >= 0) sys(NR_close, other);
		if (in != 0) sys(NR_dup2, in, 0), sys(NR_close, in);
		if (out != 1) sys(NR_dup2, out, 1), sys(NR_close, out);
		if (c->in) { if ((fd = sys(NR_open, c->in, 0, 0)) < 0) { fail(c->in, fd); sys(NR_exit, 1); }
			sys(NR_dup2, fd, 0); sys(NR_close, fd); }
		if (c->dup == 2) sys(NR_dup2, 1, 2);
		if (c->out) into(c->out, c->append, 1);
		if (c->err) into(c->err, c->eapp, 2);
		if (c->dup == 1) sys(NR_dup2, 1, 2);
		if (c->dup == 3) sys(NR_dup2, 2, 1);
		err = sys(NR_execve, path, c->argv, env);
		if (last) fail(c->argv[0], err);
		sys(NR_exit, 126);
	}
	if (err) fail(c->argv[0], err);
	if (pid < 0) { status = 1; return fail("vfork", pid), -1; }
	return pid;
}
static int builtin(struct cmd *c)	/* 1 when handled */
{
	char *n = c->argv[0]; int i, r; char b[128];
	if (!strcmp(n, "cd")) { char *d = c->argc > 1 ? c->argv[1] : getvar("HOME", 4);
		r = sys(NR_chdir, d ? d : "/"); status = r < 0 ? fail(d, r) : 0; }
	else if (!strcmp(n, "pwd")) { sys(NR_getcwd, b, sizeof b); pf("%s\n", b); status = 0; }
	else if (!strcmp(n, "exit")) { exiting = 1; if (c->argc > 1) status = num(c->argv[1], NULL); }
	else if (!strcmp(n, "export") || !strcmp(n, "set")) {
		for (i = 1; i < c->argc; i++) if (strchr(c->argv[i], '=')) setvar(c->argv[i]);
		if (c->argc < 2) for (i = 0; env[i]; i++) pf("%s\n", env[i]);
		status = 0; }
	else if (!strcmp(n, "unset")) { for (i = 1; i < c->argc; i++) setvar(c->argv[i]); status = 0; }
	else if (!strcmp(n, "wait")) { while ((r = sys(NR_wait4, -1, 0, 0, 0)) > 0) ; status = 0; }
	else if (!strcmp(n, ":")) status = 0;
	else if (!strcmp(n, ".")) { if (c->argc > 1 && (i = source(c->argv[1])) < 0) status = fail(c->argv[1], i); }
	else return 0;
	return 1;
}
static void await(int pid)
{
	int st = 0, r;
	while ((r = sys(NR_wait4, pid, &st, 0, 0)) == -4) ;
	if (r < 0) return;
	if (st & 127) { status = 128 + (st & 127);
		if ((st & 127) == 2) intr = 1, ps("\n"); else if ((st & 127) == 13) ;	/* the reader left, as in `cat x | head` */
		 else if ((st & 127) == 9) ps("killed (out of memory?)\n"); else if ((st & 127) == 11 || (st & 127) == 7 || (st & 127) == 4) ps("crashed (see dmesg)\n"); else pf("killed by signal %u\n", st & 127); }
	else status = st >> 8 & 255;
}
static void arg(struct cmd *c, char *w) { if (c->argc < NARG) c->argv[c->argc++] = w; else over = 1; }
static int syntax(void);
static int compound(int run);
static int iscompound(void) { return peek("if") || peek("while") || peek("for"); }
static char *cut, cutc;			/* source text cut short while a sub-shell reads it */
/* $(..): p is at the parenthesis. What `sh -c` prints becomes part of the word, without the last newlines. */
static void subst(void)
{
	const char *q = ++p; int depth = 1, quote = 0, fd[2], pid, i, n; char b[64], *from = ap; struct cmd c;
	for (; *p; p++) {
		if (quote) { if (*p == quote) quote = 0; else if (*p == '\\' && quote == '"' && p[1]) p++; continue; }
		if (*p == '\'' || *p == '"') quote = *p;
		else if (*p == '\\' && p[1]) p++;
		else if (*p == '(') depth++;
		else if (*p == ')' && !--depth) break;
	}
	if (!*p) { more = 1; return; }
	p++;
	if (skip || dry) return;
	memset(&c, 0, sizeof c); c.argv[0] = "sh"; c.argv[1] = "-c"; c.argv[2] = (char *)q; c.argc = 3;
	if (sys(NR_pipe2, fd, 0) < 0) return;
	((char *)p)[-1] = 0; pid = spawn(&c, 0, fd[1], fd[0], 0, 0); ((char *)p)[-1] = ')';
	sys(NR_close, fd[1]);
	while ((n = sys(NR_read, fd[0], b, sizeof b)) > 0) for (i = 0; i < n; i++) put(b[i]);
	sys(NR_close, fd[0]); if (pid > 0) await(pid);
	while (ap > from && ap[-1] == '\n') ap--;
	for (; from < ap; from++) if (*from == ' ' || *from == '\n' || *from == '\t') split = 1;
}
/* Parses one command. A loop or an if with a redirection or a pipe becomes `sh -c 'text'`. */
static int simple(struct cmd *c)
{
	char *w, *t = NULL;
	cut = NULL; over = 0; blanks();
	if (iscompound()) { w = ap; t = (char *)p; if (compound(0) < 0) return -2; ap = w; cut = (char *)p; cutc = *p; }
	memset(c, 0, sizeof *c);
	if (t) c->argv[0] = "sh", c->argv[1] = "-c", c->argv[2] = t, c->argc = 3;
	for (;;) {
		blanks();
		if (*p == '<') { p++; if (!(c->in = word())) return -1; plain(c->in); continue; }
		if (isout()) {		/* >FILE >>FILE 2>FILE 2>>FILE 2>&1 >&2 */
			int e = *p == '2', a; if (*p != '>') p++;
			a = *++p == '>'; if (a) p++;
			if (*p == '&') { p++; if (*p != (e ? '1' : '2')) return -1; p++; c->dup = !e ? 3 : c->out ? 1 : 2; continue; }
			if (!(w = word())) return -1;
			plain(w); if (e) c->err = w, c->eapp = a; else c->out = w, c->append = a;
			continue;
		}
		if (!(w = word())) break;
		if (glob && !skip && !strchr(w, '=')) {
			char *g = NULL;
			while ((g = expand(w, g))) arg(c, g);
			continue;
		}
		plain(w);
		if (split && !skip && !strchr(w, '=')) { char *f, *rest = w; while ((f = field(&rest))) arg(c, f); continue; }
		arg(c, w);
	}
	return (t && c->argc > 3) || !(c->argc || c->in || c->out || c->err) ? -1 : 0;
}
static int syntax(void) { if (!more && !dry) { fail("sh: syntax error", 22); status = 2; } intr = 1; return -1; }
static int list(int run, const char *const *stop);

static int pipeline(int run)
{
	static struct cmd c; int in = 0, fd[2], pids[8], n = 0, i, bg = 0, pid, cnt = 0; const char *q = p; char *mark = ap;
	if (run) {	/* walk to the end first: is it in the background? */
		if (pipeline(0) < 0) return -1;
		bg = *p == '&' && p[1] != '&'; p = q;
	}
	for (;;) {
		int piped;
		skip = !run;
		if ((i = simple(&c))) { if (i == -2) return -1; blanks(); if (!*p && cnt) more = 1; return syntax(); }
		cnt++;
		blanks();
		piped = *p == '|' && p[1] != '|';
		if (piped) p++, space();
		if (over && run) { over = 0; ps("too long; one by one works: for f in ..; do ..; done\n"); flush(); status = 1; intr = 1; return -1; }
		if (run && c.argc) {
			char *eq = strchr(c.argv[0], '=');
			if (!piped && !in && c.argc == 1 && eq && eq != c.argv[0] && isname(c.argv[0][0])) { setvar(c.argv[0]); status = 0; }
			else if (!piped && !in && !c.out && builtin(&c)) flush();
			else {
				if (piped && (i = sys(NR_pipe2, fd, 0)) < 0) { fail("pipe", i); break; }
				if (cut) *cut = 0;
				pid = n < 8 ? spawn(&c, in, piped ? fd[1] : 1, piped ? fd[0] : -1, bg, cmode && !piped && !in && !bg && !*p && !cut) : -1;
				if (cut) *cut = cutc;
				if (in) sys(NR_close, in);
				if (piped) sys(NR_close, fd[1]), in = fd[0]; else in = 0;
				if (pid > 0) pids[n++] = pid;
				else if (!piped) { for (i = 0; i < n; i++) sys(NR_kill, pids[i], 15); }
			}
		}
		ap = mark;
		if (!piped) break;
	}
	if (bg) { if (n) lastbg = pids[n - 1]; if (n && interactive) pf("[%d]\n", pids[n - 1]), flush(); if (run) status = 0; }
	else { int bad = status; if (n) status = 0; else status = bad; for (i = 0; i < n; i++) await(pids[i]); }
	return 0;
}
static const char *const s_then[] = { "then", 0 }, *const s_fi[] = { "else", "elif", "fi", 0 },
	*const s_do[] = { "do", 0 }, *const s_done[] = { "done", 0 };
static int cond(int run, int want)	/* body of if, after "if"/"elif" */
{
	int k, taken; (void)want;
	if (list(run, s_then) < 0) return -1;
	taken = run && !status && !intr;
	if ((k = list(taken, s_fi)) < 0) return -1;
	if (k == 0) return list(run && !taken, (const char *const[]){ "fi", 0 });
	if (k == 1) return cond(run && !taken, 0);
	if (run && !taken) status = 0;
	return 0;
}
static int compound(int run)
{
	const char *top, *end; char *mark = ap;
	if (eat("if")) return cond(run, 0) < 0 ? -1 : 0;
	if (eat("while")) {
		for (top = p; ; p = top) {
			int go;
			if (list(run, s_do) < 0) return -1;
			go = run && !status && !intr && !exiting;
			if (list(go, s_done) < 0) return -1;
			if (!go) { if (run && !intr) status = 0; return 0; }
		}
	}
	if (eat("for")) {
		char *v = word(), *w; const char *words; u32 l; int i;
		if (!v || !eat("in")) { if (!*p) more = 1; return syntax(); }
		words = p; i = skip; skip = 1; while (word()) ap = v + strlen(v) + 1;
		skip = i; space(); if (!eat("do")) { if (!*p) more = 1; return syntax(); }
		top = p;
		if (list(0, s_done) < 0) return -1;
		end = p;
		l = strlen(v);
		if (run && !intr) {	/* the whole list is worked out first, in a page of its own */
			char *b = (char *)sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0), *e, *s, *g, *old = aend;
			if ((u32)b > 0xfffff000u) return fail("sh", 12), -1;
			skip = 0; ap = b; aend = b + 4096; p = words; over = 0;
			while ((w = word())) {
				if (glob) { for (g = NULL; (g = expand(w, g)); ) ; *w = 3; }	/* \3: the pattern itself, not an item */
				else if (split) { for (s = w; (g = field(&s)); ) ; for (; s-- > w; ) if (!s[0] && s[1] == 0) s[0] = 3, s[1] = 0; }
			}
			e = ap; aend = old;
			if (over) ps("sh: the list is too long\n"), over = 0, status = 1;
			else for (s = b; s < e && !intr && !exiting; s += strlen(s) + 1) {
				if (*s == 3 || !*s) continue;
				ap = v + l; *ap++ = '='; for (g = s; *g; g++) put(*g);
				put(0); setvar(v); v[l] = 0; p = top; ap = v + l + 1;
				list(1, s_done);
			}
			sys(91, b, 4096);
		}
		p = end; ap = mark;
	}
	return 0;
}
static int command(int run)
{
	const char *top; char *mark = ap;
	blanks(); top = p;
	if (iscompound()) {
		if (compound(0) < 0) return -1;
		ap = mark; blanks();
		if (!*p || !(isout() || strchr("<|&", *p)) || (*p != '<' && !isout() && p[1] == *p)) {
			if (!run) return 0;
			p = top; return compound(1);
		}
		p = top;
	}
	return pipeline(run);
}
/* Runs commands up to a stop keyword; returns its index, -1 on error. */
static int list(int run, const char *const *stop)
{
	int i;
	for (;;) {
		space();
		if (!*p) { if (stop) { more = 1; intr = 1; return -1; } return 0; }
		for (i = 0; stop && stop[i]; i++) if (peek(stop[i])) { p += strlen(stop[i]); return i; }
		{
			int go = run && !intr && !exiting;
			for (;;) {
				if (command(go) < 0) return -1;
				blanks();
				if (*p == '&' && p[1] == '&') { p += 2; space(); go = run && !intr && !exiting && !status; }
				else if (*p == '|' && p[1] == '|') { p += 2; space(); go = run && !intr && !exiting && status; }
				else break;
				if (!*p) { more = 1; intr = 1; return -1; }
			}
		}
		if (*p == '&') p++;
		else if (*p && *p != '\n' && *p != ';' && *p != '#') return syntax();
	}
}
static int complete(const char *src)	/* 1 when no more input is needed */
{ more = intr = 0; ap = arena; aend = arena + LINE; p = src; dry = 1; list(0, NULL); dry = 0; int m = more; more = intr = 0; return !m; }
static void run(const char *src) { more = intr = 0; ap = arena; aend = arena + LINE; p = src; list(1, NULL); if (more) more = 0, syntax(); intr = 0; flush(); }

/* ---- line editor ---- */
static int key(void) { u8 c; return sys(NR_read, 0, &c, 1) == 1 ? c : -1; }
static void draw(const char *pr, const char *b, u32 n, u32 cur)
{ pf("\r%s", pr); for (u32 i = 0; i < n; i++) pc(b[i]); ps("\033[K"); if (n > cur) pf("\033[%uD", n - cur); flush(); }
static u32 tab(char *b, u32 n, u32 max)
{
	char *const d = arena; char dir[96], best[64]; u32 s = n, sl, k, bl = 0; int fd, hits = 0, first; long r, o;
	while (s && !strchr(" |;&<>", b[s - 1])) s--;
	for (k = s; k && b[k - 1] == ' '; k--) ;
	first = !k || strchr("|;&", b[k - 1]);
	for (sl = n; sl > s && b[sl - 1] != '/'; sl--) ;
	if (sl > s) { if (sl - s >= sizeof dir) return n; memcpy(dir, b + s, sl - s); dir[sl - s] = 0; }
	else memcpy(dir, first ? "/bin" : ".", first ? 5 : 2);
	if ((fd = sys(NR_open, dir, 0, 0)) < 0) return n;
	while ((r = sys(NR_getdents64, fd, d, 512)) > 0)
		for (o = 0; o < r; ) {
			struct dirent64 *e = (void *)(d + o); u32 l = strlen(e->name); o += e->reclen;
			if (e->name[0] == '.' || l >= sizeof best || strncmp(e->name, b + sl, n - sl) || l < n - sl) continue;
			if (!hits++) { memcpy(best, e->name, l + 1); bl = l; if (e->type == 4) best[bl++] = '/'; else best[bl++] = ' '; }
			else for (k = 0; k < bl; k++) if (k >= l || best[k] != e->name[k]) bl = k;
		}
	sys(NR_close, fd);
	for (k = n - sl; hits && k < bl && n < max - 1; k++) b[n++] = best[k];
	return n;
}
static int edit(const char *pr, char *b, u32 max)	/* length, or -1 at EOF, -2 on ^C */
{
	u32 n = 0, cur = 0; int c, h = nhist;
	draw(pr, b, 0, 0);
	for (;;) {
		if ((c = key()) < 0) return -1;
		if (c == 27) { c = key(); if (c == '[' || c == 'O') { c = key(); if (c == '3') key(), c = 'X'; c |= 256; } else continue; }
		if (c == '\r' || c == '\n') { b[n] = 0; ps("\n"); flush(); return n; }
		if (c == 3) { ps("^C\n"); return -2; }
		if (c == 4 && !n) { ps("\n"); return -1; }
		if ((c == 8 || c == 127) && cur) { memmove(b + cur - 1, b + cur, n - cur); cur--, n--; if (cur == n) { ps("\b \b"); flush(); continue; } }
		else if (c == (256 | 'X') && cur < n) { memmove(b + cur, b + cur + 1, n - cur - 1); n--; }
		else if (c == (256 | 'D') && cur) cur--;
		else if (c == (256 | 'C') && cur < n) cur++;
		else if (c == 1 || c == (256 | 'H')) cur = 0;
		else if (c == 5 || c == (256 | 'F')) cur = n;
		else if (c == 21) n = cur = 0;
		else if (c == 12) ps("\033[H\033[2J");
		else if (c == '\t') { if (cur == n) cur = n = tab(b, n, max); }
		else if (c == (256 | 'A') || c == (256 | 'B')) {
			int t = h + (c == (256 | 'A') ? -1 : 1);
			if (t < 0 || t < nhist - 4 || t > nhist) continue;
			h = t; n = 0;
			if (h < nhist) { n = strlen(hist[h % 4]); if (n >= max) n = max - 1; memcpy(b, hist[h % 4], n); }
			cur = n;
		}
		else if (c >= 32 && c < 256 && c != 127 && n < max - 1) {
			memmove(b + cur + 1, b + cur, n - cur); b[cur++] = c; n++;
			if (cur == n) { pc(c); flush(); continue; }
		} else continue;
		draw(pr, b, n, cur);
	}
}
static void prompt(char *b)
{
	char d[80]; long r = sys(NR_getcwd, d, sizeof d);
	if (r <= 0) d[0] = 0;
	r = strlen(d); memcpy(b, "\033[32mpico\033[0m:", 14); memcpy(b + 14, d, r); memcpy(b + 14 + r, "# ", 3);
}
static void interact(void)
{
	char pr[112]; int r; u32 n = 0;
	for (;;) {
		while (sys(NR_wait4, -1, 0, 1, 0) > 0) ;	/* reap background jobs */
		if (!n) prompt(pr);
		if (tty) { on_tty(1); r = edit(n ? "> " : pr, line + n, LINE - 1 - n); on_tty(0); flush(); }
		else { for (r = 0; r + n < LINE - 2; r++) { int c = key(); if (c < 0) { if (!r) r = -1; break; } if (c == '\n') break; line[n + r] = c; }
			if (r >= 0) line[n + r] = 0; }
		if (r == -2) { n = 0; continue; }
		if (r < 0) return;
		if (r && r < 96 && tty && (!nhist || strcmp(hist[(nhist - 1) % 4], line + n)))
			memcpy(hist[nhist++ % 4], line + n, r + 1);
		if (!complete(line) && n + r < LINE - 2) { n += r; line[n++] = '\n'; line[n] = 0; continue; }
		n = 0;
		run(line);
		if (exiting) return;
	}
}
/* Maps a script; the caller owns the pages. */
static char *slurp(const char *f, u32 *len)
{
	struct stat64 st; char *b; long r; u32 t = 0; int fd = sys(NR_open, f, 0, 0);
	if (fd < 0) return (char *)(long)fd;
	sys(NR_stat64, f, &st); *len = (u32)st.size + 1;
	b = (char *)sys(NR_mmap2, 0, *len, 3, 0x22, -1, 0);
	if ((u32)b <= 0xfffff000u) {
		while (t < (u32)st.size && (r = sys(NR_read, fd, b + t, (u32)st.size - t)) > 0) t += r;
		b[t] = 0;
	}
	sys(NR_close, fd); return b;
}
static int source(const char *f)
{
	const char *op = p; char *oa = ap, *b; u32 n;
	b = slurp(f, &n); if ((u32)b > 0xfffff000u) return (long)b;
	p = b; list(1, NULL); if (more) more = 0, syntax();
	sys(91, b, n); p = op; ap = oa; return 0;
}
int sh_main(int c, char **v)
{
	int i; env[0] = NULL;
	for (i = 0; environ[i]; i++) if (i < NENV) setvar(environ[i]);
	if (c > 2 && !strcmp(v[1], "-c")) { pos = v + 2; npos = c - 2; cmode = 1; run(v[2]); return status; }
	if (c > 1) {
		u32 n; char *b = slurp(v[1], &n);
		if ((u32)b > 0xfffff000u) return fail(v[1], (long)b), 127;
		pos = v + 1; npos = c - 1; run(b); return status;
	}
	tty = sys(NR_ioctl, 0, 0x5401, &cooked) >= 0 && cooked.l & 2;	/* `ssh host sh` without a terminal is raw */
	interactive = tty; sigint(1);
	if (v[0][0] == '-') run(". /etc/profile");
	interact();
	return status;
}
