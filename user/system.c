/* commands about the system: processes, memory, time, power */
#include "pico.h"
#define FB scratch			/* small files from /proc */
#define DB (scratch + 1408)		/* directory entries, 512 */
/* ---- processes ---- */
#include "users.c"
struct proc { int pid, ppid, sid, tty; char st, name[20]; u32 ticks, start, vsz, rss; };
static const char *skip(const char *p, int n) { while (n-- && *p) { while (*p == ' ') p++; while (*p && *p != ' ') p++; } while (*p == ' ') p++; return p; }
static void pathof(int pid, char *b) { char d[12]; int k = 12; do d[--k] = '0' + pid % 10; while (pid /= 10); memcpy(b, "/proc/", 6); memcpy(b + 6, d + k, 12 - k); b[18 - k] = 0; }
static int procfile(int pid, const char *what, char *b, u32 n)
{ char p[40] = "/proc/", d[12]; int k = 12, l = 6; do d[--k] = '0' + pid % 10; while (pid /= 10); memcpy(p + l, d + k, 12 - k); l += 12 - k; p[l++] = '/'; memcpy(p + l, what, strlen(what) + 1); return load(p, b, n); }
static int getproc(int pid, struct proc *p)
{
	char *a, *z, *q; const char *f;
	if (procfile(pid, "stat", FB, 512) <= 0 || !(a = strchr(FB, '('))) return -1;
	for (z = q = a; *q; q++) if (*q == ')') z = q;
	*z = 0; { u32 l = strlen(a + 1); if (l > 19) l = 19; memcpy(p->name, a + 1, l); p->name[l] = 0; }
	p->pid = pid; p->st = z[2]; f = z + 4; p->ppid = num(f, NULL); p->sid = num(f = skip(f, 2), NULL); p->tty = num(f = skip(f, 1), NULL);
	f = skip(f, 7); p->ticks = num(f, &f); f = skip(f, 0); p->ticks += num(f, NULL); f = skip(f, 7); p->start = num(f, NULL); p->vsz = num(skip(f, 1), NULL) >> 10;
	p->rss = 0; if (procfile(pid, "statm", FB, 80) > 0) p->rss = num(skip(FB, 5), NULL) * 4;
	return 0;
}
static int procs(int (*f)(struct proc *, void *), void *arg)
{
	int fd = sys(NR_open, "/proc", 0, 0), ret = 0; long r, o; struct proc p;
	while ((r = sys(NR_getdents64, fd, DB, 512)) > 0)
		for (o = 0; o < r; ) { struct dirent64 *e = (void *)(DB + o); o += e->reclen; if (e->name[0] >= '0' && e->name[0] <= '9' && !getproc(num(e->name, NULL), &p)) ret |= f(&p, arg); }
	sys(NR_close, fd); return ret;
}
static void command_line(struct proc *p, u32 max)
{
	long r = procfile(p->pid, "cmdline", FB, 256), i; u32 l;
	if (r <= 0) { pf("[%s]", p->name); return; }
	while (r && !FB[r - 1]) r--;
	for (i = l = 0; i < r && l < max; i++, l++) pc((u8)FB[i] < ' ' ? ' ' : FB[i]);
}
static u32 up_ticks(void) { struct ts t; sys(NR_clock_gettime, 1, &t); return (u32)t.s * 100 + (u32)t.ns / 10000000; }
static void ttyname(struct proc *p) { if (p->tty >> 8 == 229) pf("hvc%-4d", p->tty & 255); else if (p->tty >> 8 == 3) pf("ttyp%-3d", p->tty & 255); else pf("%-7s", "?"); }
static void belongs(int pid, char *b) { char f[32]; struct stat64 st; u32 i; pathof(pid, f); if (sys(NR_stat64, f, &st) < 0) st.uid = 0; ownername(st.uid, 0, b); for (i = 0; b[i]; i++) if (i == 8) b[i] = 0; }
struct psopt { int style; u32 now, total, wall, width; const char *rule; };
static int ps1(struct proc *p, void *a)
{
	struct psopt *o = a; struct when w; char u[16]; u32 age = o->now - p->start, cpu = age ? p->ticks * 1000 / age : 0, s = p->ticks / 100;
	belongs(p->pid, u);
	if (o->style == 0) pf("%5d %-8s %2u:%02u ", p->pid, u, s / 60, s % 60);
	else {
		when(o->wall - age / 100, o->rule, &w);
		if (o->style == 1) { pf("%-8s %5d %2u.%u %2u.%u %6u %5u ", u, p->pid, cpu / 10, cpu % 10, p->rss * 1000 / o->total / 10, p->rss * 1000 / o->total % 10, p->vsz, p->rss); ttyname(p); pf(" %c%c  %02d:%02d %3u:%02u ", p->st, p->sid == p->pid ? 's' : ' ', w.h, w.mi, s / 60, s % 60); }
		else { pf("%-8s %5d %5d %2u %02d:%02d ", u, p->pid, p->ppid, cpu / 10, w.h, w.mi); ttyname(p); pf(" %02u:%02u:%02u ", s / 3600, s / 60 % 60, s % 60); }
	}
	command_line(p, o->width > 40 ? o->width - (o->style ? 60 : 21) : 200); pc('\n'); return 0;
}
static u32 mem(const char *k) { char *p = strstr(FB, k); return p ? num(skip(p, 1), NULL) : 0; }
int ps_main(int c, char **v)
{
	struct psopt o = { 0 }; char rb[80]; struct ts t; int i;
	for (i = 1; i < c; i++) { if (strchr(v[i], 'u') || strchr(v[i], 'x')) o.style = 1; if (strchr(v[i], 'f') || strchr(v[i], 'l')) o.style = 2; }
	load("/proc/meminfo", FB, 1024); o.total = mem("MemTotal"); if (!o.total) o.total = 1;
	o.now = up_ticks(); sys(NR_clock_gettime, 0, &t); o.wall = t.s; o.rule = tzrule(rb); o.width = width(1);
	ps(o.style == 0 ? "  PID USER      TIME COMMAND\n" : o.style == 1 ? "USER       PID %CPU %MEM    VSZ   RSS TTY     STAT START  TIME COMMAND\n" : "UID        PID  PPID  C STIME TTY         TIME CMD\n");
	return procs(ps1, &o);
}
struct topt { int n; struct { int pid; u32 ticks, d, rss; } a[24], old[24]; int nold; };
static int top1(struct proc *p, void *a)
{
	struct topt *t = a; int i; if (t->n == 24) return 0;
	t->a[t->n].pid = p->pid; t->a[t->n].rss = p->rss; t->a[t->n].ticks = p->ticks; t->a[t->n].d = p->ticks;
	for (i = 0; i < t->nold; i++) if (t->old[i].pid == p->pid) t->a[t->n].d = p->ticks - t->old[i].ticks;
	t->n++; return 0;
}
static void uptime_line(void);
int top_main(int c, char **v)
{
	struct termios was, raw; struct topt t; const char *a[2] = { NULL, NULL }; u32 f = opts(&c, &v, "bn:d:", a), left = a[0] ? num(a[0], NULL) : ~0u, wait = a[1] ? num(a[1], NULL) * 1000 : 2000, last = 0, now, total, w = width(1), idle0 = 0, idle; int i, j, tty; struct { int fd; short ev, re; } p = { 0, 1, 0 }; u16 ws[4] = { 0 }; int batch = f & 1; char k = 0, by = 'P';
	t.nold = 0; tty = !batch && w && term(0, &was); if (tty) { raw = was; raw.l &= ~(2 | 8); raw.cc[6] = 1; raw.cc[5] = 0; sys(NR_ioctl, 0, 0x5402, &raw); sys(NR_ioctl, 1, 0x5413, ws); ps("\033[?1049h"); }
	if (!w) w = 80;
	for (; left--; ) {
		int running = 0, shown; u32 el, busy;
		t.n = 0; procs(top1, &t); now = up_ticks(); el = last ? now - last : now; if (!el) el = 1;
		load("/proc/stat", FB, 256); idle = num(skip(FB, 4), NULL) + num(skip(FB, 5), NULL); busy = idle - idle0 > el ? 0 : 1000 - (idle - idle0) * 1000 / el; if (!last) busy = idle > el ? 0 : 1000 - idle * 1000 / el; if (busy > 1000) busy = 0;
		idle0 = idle; last = now;
		for (i = 1; i < t.n; i++) for (j = i; j && (by == 'M' ? t.a[j].rss > t.a[j - 1].rss : by == 'T' ? t.a[j].ticks > t.a[j - 1].ticks : t.a[j].d > t.a[j - 1].d); j--) { __typeof__(t.a[0]) x = t.a[j]; t.a[j] = t.a[j - 1]; t.a[j - 1] = x; }
		if (tty) ps("\033[H");
		ps("top -"); uptime_line(); if (tty) ps("\033[K"); load("/proc/meminfo", FB, 1024); total = mem("MemTotal"); if (!total) total = 1;
		pf("\nTasks: %d total   %%Cpu: %u.%u used, %u.%u idle%s\n", t.n, busy / 10, busy % 10, (1000 - busy) / 10, (1000 - busy) % 10, tty ? "\033[K" : "");
		pf("KiB Mem: %u total, %u free, %u used, %u cache%s\n%s\n", total, mem("MemFree"), total - mem("MemFree") - mem("Cached"), mem("Cached"), tty ? "\033[K" : "", tty ? "\033[K" : "");
		pf("%s  PID USER      VIRT   RES S  %%CPU %%MEM     TIME+ COMMAND%s\n", tty ? "\033[7m" : "", tty ? "\033[K\033[0m" : "");
		shown = ws[0] > 6 ? ws[0] - 6 : 18;
		for (i = 0; i < t.n && i < shown; i++) {
			struct proc q; u32 pct = t.a[i].d * 1000 / el; if (getproc(t.a[i].pid, &q)) continue;
			running += q.st == 'R'; if (pct > 1000) pct = 1000;
			pf("%5d root   %6u %5u %c %3u.%u %2u.%u %4u:%02u.%02u ", q.pid, q.vsz, q.rss, q.st, pct / 10, pct % 10, q.rss * 1000 / total / 10, q.rss * 1000 / total % 10, q.ticks / 6000, q.ticks / 100 % 60, q.ticks % 100);
			command_line(&q, w > 60 ? w - 53 : 20); ps(tty ? "\033[K\n" : "\n");
		}
		if (tty) ps("\033[J");
		flush(); (void)running;
		memcpy(t.old, t.a, sizeof t.a); t.nold = t.n;
		if (!left) break;
		if (tty) { if (sys(NR_poll, &p, 1, wait) > 0) { if (sys(NR_read, 0, &k, 1) != 1 || k == 'q' || k == 3) break; if (strchr("PMT", k & ~32)) by = k & ~32; if (k == 'k') { char b[8]; long r; sys(NR_ioctl, 0, 0x5402, &was); ps("\033[5;1H\033[KNumber of the program to end: "); flush(); r = sys(NR_read, 0, b, 7); if (r > 1) b[r] = 0, sys(NR_kill, num(b, NULL), 15); sys(NR_ioctl, 0, 0x5402, &raw); } } } else nap(wait);
	}
	if (tty) { ps("\033[H\033[2J\033[?1049l"); flush(); sys(NR_ioctl, 0, 0x5402, &was); }
	return 0;
}
static const char signames[] = "\1HUP\0\2INT\0\3QUIT\0\6ABRT\0\11KILL\0\12USR1\0\13SEGV\0\14USR2\0\15PIPE\0\16ALRM\0\17TERM\0\21CHLD\0\22CONT\0\23STOP\0\24TSTP\0";
const char *signame(int n) { const char *q; for (q = signames; *q; q += strlen(q) + 1) if (*q == n) return q + 1; return "EXIT"; }
int signum(const char *s)
{ const char *q; if (*s >= '0' && *s <= '9') return num(s, NULL); if (!strncmp(s, "SIG", 3)) s += 3; if (!strcmp(s, "EXIT")) return 0; for (q = signames; *q; q += strlen(q) + 1) if (!strcmp(q + 1, s)) return *q; return -1; }
static int sigarg(int *c, char ***v)	/* -9, -KILL, -s KILL */
{ int s = 15; char *a = *c > 1 ? (*v)[1] : ""; if (a[0] == '-' && a[1]) { if (a[1] == 's' && !a[2] && *c > 2) { s = signum((*v)[2]); (*v)++; (*c)--; } else s = signum(a + 1); (*v)++; (*c)--; } return s; }
int kill_main(int c, char **v)
{
	int s, i, ret = 0; long r;
	if (c > 1 && !strcmp(v[1], "-l")) { const char *q; for (q = signames; *q; q += strlen(q) + 1) pf("%2d) SIG%s\n", *q, q + 1); return 0; }
	if ((s = sigarg(&c, &v)) < 0) return bad("unknown signal, see kill -l");
	if (c < 2) return usage();
	for (i = 1; i < c; i++) { const char *p = v[i]; int neg = *p == '-', pid = num(p + neg, NULL); if (!(p[neg] >= '0' && p[neg] <= '9')) { ret = fail(p, 22); continue; } if ((r = sys(NR_kill, neg ? -pid : pid, s)) < 0) ret = fail(v[i], r); }
	return ret;
}
struct match { char **names; int n, sig, part, print, hits, list; };
static int __attribute__((noinline)) called(int pid, char *b, u32 n)	/* how it was called, without the folders: programs in PicoLyne and C that are run from their text have another name for the kernel */
{ char *s; if (procfile(pid, "cmdline", b, n) <= 0) return 0; for (s = b; *s; s++) if (*s == '/') memmove(b, s + 1, strlen(s + 1) + 1), s = b - 1; return b[0]; }
static int match1(struct proc *p, void *a)
{
	struct match *m = a; int i; if (p->pid == sys(NR_getpid)) return 0;
	char b[80]; const char *w = called(p->pid, b, sizeof b) ? b : p->name; for (i = 0; i < m->n; i++) if (m->part ? strstr(p->name, m->names[i]) || strstr(w, m->names[i]) : !strcmp(p->name, m->names[i]) || !strcmp(w, m->names[i])) {
		if (m->print) { pf(m->part ? "%d" : m->hits ? " %d" : "%d", p->pid); if (m->list) pf(" %s", w); if (m->part) pc('\n'); } else sys(NR_kill, p->pid, m->sig);
		m->hits++; break;
	}
	return 0;
}
int killall_main(int c, char **v)	/* killall, pkill, pgrep, pidof */
{
	struct match m = { .part = me[1] == 'k' || me[1] == 'g', .print = me[1] == 'g' || (me[1] == 'i' && me[2] == 'd') };
	if (!m.print && (m.sig = sigarg(&c, &v)) < 0) return bad("unknown signal, see kill -l");
	if (m.print && c > 1 && v[1][0] == '-') { m.list = v[1][1] == 'l' || v[1][1] == 'a'; v++; c--; }
	if (c < 2) return usage();
	m.names = v + 1; m.n = c - 1; procs(match1, &m);
	if (m.print && !m.part && m.hits) pc('\n');
	if (!m.hits && !m.print && !m.part) fail(v[1], 3);
	return !m.hits;
}
static int users1(struct proc *p, void *a) { if (p->sid == p->pid && p->tty) ++*(int *)a; return 0; }
static void uptime_line(void)
{
	struct ts t; struct when w; char rb[80], *p; u32 q; int n = 0;
	sys(NR_clock_gettime, 0, &t); when(t.s, tzrule(rb), &w); stamp(" %H:%M:%S up ", t.s, &w);
	sys(NR_clock_gettime, 1, &t); q = (u32)t.s / 60; if (q >= 1440) pf("%u day%s, ", q / 1440, q >= 2880 ? "s" : "");
	if (q % 1440 >= 60) pf("%u:%02u", q / 60 % 24, q % 60); else pf("%u min", q % 60);
	procs(users1, &n); pf(",  %d user%s", n, n == 1 ? "" : "s");
	if (load("/proc/loadavg", FB, 40) > 0) { ps(",  load average: "); for (n = 0, p = FB; *p && n < 3; p++) { if (*p == ' ') { if (++n < 3) ps(", "); } else pc(*p); } }
}
int uptime_main(int c, char **v)
{ struct ts t; u32 f = opts(&c, &v, "ps", NULL), m, h; struct when w; char rb[80]; sys(NR_clock_gettime, 1, &t); m = (u32)t.s / 60; h = m / 60 % 24;
  if (f & 1) { ps("up "); if (m >= 1440) pf("%u day%s, ", m / 1440, m < 2880 ? "" : "s"); if (h) pf("%u hour%s, ", h, h == 1 ? "" : "s"); pf("%u minute%s\n", m % 60, m % 60 == 1 ? "" : "s"); return 0; }
  if (f & 2) { m = t.s; sys(NR_clock_gettime, 0, &t); when(t.s - m, tzrule(rb), &w); stamp("%F %T\n", t.s - m, &w); return 0; }
  uptime_line(); pc('\n'); return 0; }
static int who1(struct proc *p, void *a) { (void)a; if (p->sid == p->pid && p->tty) { pf("root     "); ttyname(p); pf(p->tty & 255 ? "  network\n" : "  USB\n"); } return 0; }
int who_main(int c, char **v) { (void)c; (void)v; return procs(who1, NULL); }
/* ---- memory, names ---- */
int free_main(int c, char **v)
{
	u32 f = opts(&c, &v, "hmkb", NULL), t, fr, ca, av, x[6]; int i;
	if (load("/proc/meminfo", FB, 1024) <= 0) return fail("/proc/meminfo", 5);
	t = mem("MemTotal"); fr = mem("MemFree"); ca = mem("\nCached") + mem("Buffers"); av = mem("MemAvailable");
	x[0] = t; x[1] = t - fr - ca; x[2] = fr; x[3] = 0; x[4] = ca; x[5] = av;
	ps("               total        used        free      shared  buff/cache   available\nMem:    ");
	for (i = 0; i < 6; i++) if (f & 1) pf("%10uKi", x[i]); else pf("%12u", f & 2 ? x[i] >> 10 : f & 8 ? x[i] << 10 : x[i]);
	ps(f & 1 ? "\nSwap:            0B          0B          0B\n" : "\nSwap:              0           0           0\n");
	return 0;
}
int uname_main(int c, char **v)
{
	char (*u)[65] = (void *)scratch; u32 f = opts(&c, &v, "asnrvmpo", NULL); int i, k = 0; static const u8 at[] = { 0, 1, 2, 3, 4 };
	sys(NR_uname, u); if (!strcmp(me, "arch")) f = 32;
	if (!f) f = 2;
	if (f & 1) f = 0x3e | 128;
	if (f & 64) f |= 32;
	for (i = 0; i < 5; i++) if (f >> (i + 1) & 1) pf(k++ ? " %s" : "%s", u[at[i]]);
	if (f & 128) pf(k++ ? " %s" : "%s", "GNU/Linux" + 4);
	pc('\n'); return 0;
}
int hostname_main(int c, char **v)
{
	char (*u)[65] = (void *)scratch, q[40] = "host "; u32 l, i; long r;
	if (c > 1 && v[1][0] == '-') { if (v[1][1] == 'I' || v[1][1] == 'i') { if ((r = pico("ifcfg", FB, 200)) >= 0 && FB[0] == 'u') { char *p = strchr(FB + 3, ' '); if (p) *p = 0; pf("%s\n", FB + 3); } return 0; } c = 1; }
	if (c < 2) { sys(NR_uname, u); pf("%s\n", u[1]); return 0; }
	l = strlen(v[1]); for (i = 0; i < l; i++) { char k = v[1][i]; if (!((k | 32) >= 'a' && (k | 32) <= 'z') && !(k >= '0' && k <= '9') && !(k == '-' && i)) break; }
	if (!l || l > 23 || i < l) return bad("letters, digits and '-', at most 23");
	if ((r = sys(NR_sethostname, v[1], l)) < 0) return fail(v[1], r);
	memcpy(q + 5, v[1], l + 1); pico(q, NULL, 0); q[5 + l] = '\n';
	return store("/etc/hostname", q + 5, l + 1);
}
int nproc_main(int c, char **v) { (void)c; (void)v; ps("1\n"); return 0; }
int tty_main(int c, char **v) { long r = sys(NR_readlink, "/proc/self/fd/0", FB, 80), t = term(0, NULL); (void)c; (void)v; if (!t || r <= 0) { ps("not a tty\n"); return 1; } FB[r] = 0; pf("%s\n", FB); return 0; }
int env_main(int c, char **v)
{
	char *e[24]; int i = 1, n = 0, k;
	if (c == 1 || !strcmp(me, "printenv")) { if (c > 1) { const char *x = env(v[1]); if (!x) return 1; pf("%s\n", x); return 0; } for (i = 0; environ[i]; i++) pf("%s\n", environ[i]); return 0; }
	if (!strcmp(v[1], "-i")) i++; else for (; environ[n] && n < 20; n++) e[n] = environ[n];
	for (; i < c && strchr(v[i], '='); i++) { u32 l = strchr(v[i], '=') - v[i] + 1; for (k = 0; k < n && strncmp(e[k], v[i], l); k++) ; if (k < 23) { e[k] = v[i]; if (k == n) n++; } }
	e[n] = NULL; environ = e; if (i < c) return run(v + i);
	for (i = 0; e[i]; i++) pf("%s\n", e[i]);
	return 0;
}
int which_main(int c, char **v)
{
	int i, ret = 0; struct stat64 st; u32 all = opts(&c, &v, "ab", NULL), where = me[2] == 'e'; if (!c) return usage();
	for (i = 0; i < c; i++) {
		const char *d = env("PATH"); int hit = 0; u32 l = strlen(v[i]), k;
		if (where) pf("%s:", v[i]); for (; d && *d && (!hit || all); d += k + (d[k] == ':')) { for (k = 0; d[k] && d[k] != ':'; k++) ; if (k + l > 100) continue; memcpy(FB, d, k); FB[k] = '/'; memcpy(FB + k + 1, v[i], l + 1); if (sys(NR_stat64, FB, &st) >= 0 && ISREG(st.mode)) { pf(where ? " %s" : "%s\n", FB); hit = 1; } }
		if (where) pc('\n'); if (!hit) ret = 1;
	}
	return ret;
}
int nohup_main(int c, char **v) { u32 sa[5] = { 1 }; if (c < 2) return usage(); if (me[0] == 'n' && me[1] == 'o') sys(NR_sigaction, 1, sa, 0, 8); return run(v + 1); }
static const char shhelp[] = "\n\nScripts and lines work as in other shells:\n"
	"    A | B   A && B   A || B   A ; B   A &   ! A   ( A )   { A; }   > >> < 2> 2>&1 &> <<END\n"
	"    if A; then B; elif C; then D; else E; fi      while A; do B; done      until A; do B; done\n"
	"    for X in A B *.txt; do C; done                case $X in a*|b) A ;; *) B ;; esac\n"
	"    for ((I=0; I<9; I++)); do A; done             ((X += 1))   [[ $X == a* && $Y =~ ^[0-9]+$ ]]\n"
	"    NAME() { A; }   break  continue  return  exit  shift  read  eval  exec  set -e -x  wait  type  let  getopts\n"
	"    $X ${X:-default} ${#X} ${X%.txt} ${X#*/} ${X/a/b} ${X//a/b} ${X^^} $? $# $@ $! $$ $RANDOM $(A) $((1 + 2))\n"
	"    * ? [a-z] {a,b} {1..5} ~ '..' \"..\" #\n"
	"    trap 'rm -f $T' EXIT      when the shell ends, also by Ctrl-C or kill; trap 'A' INT TERM HUP USR1  instead of ending\n"
	"    trap '' INT  ignores a signal, trap - INT  as at the beginning, trap  shows what is set\n"
	"!! is the line before, !$ its last word.\n"
	"Keys: Tab completes, the arrows go through the history, Ctrl-R searches it, Ctrl-A -E -U -K -W -L edit.\n"
	"All variables are exported. There are no arrays.\n";
int manual(const char *name);	/* pack.c */
static int own_word(const char *n, const char *l) { const char *p = l; u32 k = strlen(n); while ((p = strstr(p, n))) { if (p > l && p[-1] == ' ' && p[k] == ' ') return 1; p++; } return 0; }
int man_main(int c, char **v)
{
	const struct applet *a; const char *h = NULL, *w, *n; int p[2], pid = 0, st; struct stat64 there_; if (c < 2) { ps("What manual page do you want?\nFor example, try 'man ls'; 'help' lists the commands, 'man -k WORD' searches.\n"); return 1; }
	if (!strcmp(v[1], "-k") || me[0] == 'a') {	/* apropos */
		int hits = 0; const char *x = v[c - 1]; for (a = applets; a->name; a++) { n = APP_NAME(a); if (*n == 2 || n[strlen(n) + 1] == 1) continue; h = helptext(a, &w); if (strstr(n, x) || strstr(w, x)) pf("%s - %s\n", n, w), hits++; }
		if (!hits) pf("%s: nothing appropriate\n", x); return !hits;
	}
	if (c > 2 && v[1][0] >= '0' && v[1][0] <= '9') v++;
	n = v[1]; if (!command(n) && own_word(n, " cd pwd exit export set unset wait source read shift break continue return eval exec type command history local umask logout alias unalias jobs fg bg trap let readonly declare getopts if for while case ")) n = "sh"; if (!(a = command(n)) && own_word(n, " desktop codelyne ") && sys(NR_stat64, "/bin/desktop", &there_) >= 0) ;	/* a program of its own, with a page */ else if (!a || n[0] == 2) { pf("No manual entry for %s\n", n); return 16; }
	if (width(1) && term(0, NULL) && sys(NR_pipe2, p, 02000000) >= 0) {	/* page by page */
		const char *l[] = { "less", NULL }; if (!(pid = vfork())) { sys(NR_dup2, p[0], 0); sys(NR_execve, "/bin/less", l, environ); sys(NR_exit, 127); }
		sys(NR_close, p[0]); ofd = p[1]; { u32 sa[5] = { 1 }; sys(NR_sigaction, 13, sa, 0, 8); }
	}
	if (!a) w = "windows in the terminal, and an editor for programs"; else h = helptext(a, &w); pf("\033[1mNAME\033[0m\n    %s - %s\n\n\033[1mSYNOPSIS\033[0m\n    %s ", n, w, n); while (a && h < w - 1) pc(*h++);
	ps("\n\n\033[1mDESCRIPTION\033[0m\n"); if (!manual(n)) ps(a && a->fn + (long)&a->fn == (long)sh_main ? shhelp + 2 : "    There is not more to it.\n"); flush();
	if (pid > 0) { sys(NR_close, p[1]); ofd = 1; while (sys(NR_wait4, pid, &st, 0, 0) == -4) ; }
	return 0;
}
int dmesg_main(int c, char **v)
{
	u32 f = opts(&c, &v, "cCwf", NULL); long r = sys(NR_syslog, 10, 0, 0), i; char *b; int nl = 1;
	if (f & 2) { sys(NR_syslog, 5, 0, 0); return 0; }
	if (r <= 0) return fail("dmesg", r);
	b = (char *)sys(NR_mmap2, 0, r, 3, 0x22, -1, 0); if (BADPTR(b)) return fail("dmesg", 12);
	r = sys(NR_syslog, f & 1 ? 4 : 3, b, r);
	for (i = 0; i < r; i++) { if (nl && b[i] == '<') while (i < r && b[i] != '>') i++; else pc(b[i]); nl = b[i] == '\n'; }
	if (f & 12) {	/* what comes from now on: "LEVEL,NUMBER,MICROSECONDS,-;TEXT" */
		int fd = sys(NR_open, "/dev/kmsg", 0, 0); if (fd < 0) return fail("/dev/kmsg", fd);
		sys(NR_lseek, fd, 0, 2); flush();
		while ((r = sys(NR_read, fd, scratch, 1024)) > 0 || r == -32) if (r > 0) {
			const char *p = scratch, *e, *t = "0"; u32 n = 0; scratch[r] = 0; for (i = 0; i < 2 && (p = strchr(p, ',')); i++) p++;
			if (p) for (t = p; *p >= '0' && *p <= '9'; p++) n++;
			if (p && (p = strchr(p, ';')) && (e = strchr(p, '\n'))) { pc('['); for (i = 0; i < (long)n; i++) { if (i + 6 == (long)n) pc('.'); pc(t[i]); } ps("] "); while (++p <= e) pc(*p); flush(); }
		}
	}
	return 0;
}
/* ---- time ---- */
int sleep_main(int c, char **v)
{
	struct ts t = { 0, 0 }; const char *e; u32 m = 100000000; int i; if (c < 2) return usage();
	for (i = 1; i < c; i++) { u32 s = num(v[i], &e); if (*e == '.') while (*++e >= '0' && *e <= '9') if (m) t.ns += (*e - '0') * m, m /= 10; t.s += *e == 'm' ? s * 60 : *e == 'h' ? s * 3600 : *e == 'd' ? s * 86400 : s; }
	while (sys(NR_nanosleep, 1, 0, &t, &t) == -4) ;
	return 0;
}
int timeout_main(int c, char **v)
{
	const char *e; u32 ms, t; int pid, st = 0; struct ts a, b; volatile long err = 0; const char *n; struct termios tt; int all; if (c < 3) return usage();
	all = !term(0, &tt);	/* what the command has started ends with it; not when it talks to a terminal, where only one group may read the keys */
	n = whereis(v[2], FB); ms = num(v[1], &e); ms = *e == 'm' ? ms * 60000 : *e == 'h' ? ms * 3600000 : ms * 1000; if (*e == '.') ms += (e[1] - '0') * 100;
	flush(); sys(NR_clock_gettime, 1, &a); if (!(pid = vfork())) { if (all) sys(57, 0, 0), sys(172, 1, 15); err = sys(NR_execve, n, v + 2, environ); sys(NR_exit, 127); } if (err) return fail(v[2], err) + 126;
	while (!sys(NR_wait4, pid, &st, 1, 0)) { sys(NR_clock_gettime, 1, &b); t = (u32)(b.s - a.s) * 1000 + ((int)b.ns - (int)a.ns) / 1000000; if (t >= ms) { sys(NR_kill, all ? -pid : pid, t > ms + 2000 ? 9 : 15); if (t > ms + 2100) { sys(NR_wait4, pid, &st, 0, 0); return 124; } } nap(t < 200 ? 10 : 50); }
	return st & 127 ? 124 : st >> 8 & 255;
}
static int readtime(const char *s, const char *rule, u32 *t)	/* @N, YYYY-MM-DD[ HH:MM[:SS]], HH:MM[:SS] */
{
	struct when w; u32 y, m, d, h = 0, mi = 0, se = 0; struct ts now; const char *p = s; int i;
	if (*s == '@') { *t = num(s + 1, NULL); return 0; }
	sys(NR_clock_gettime, 0, &now); when(now.s, rule, &w); if (!strcmp(s, "now")) { *t = now.s; return 0; }
	y = num(p, &p); if (*p == '-') { m = num(p + 1, &p); if (*p != '-') return -1; d = num(p + 1, &p); while (*p == ' ' || *p == 'T') p++; if (*p) h = num(p, &p); } else { h = y; y = w.y; m = w.mo; d = w.d; if (*p != ':') return -1; }
	if (*p == ':') mi = num(p + 1, &p); if (*p == ':') se = num(p + 1, &p);
	if (*p || y < 1970 || y > 2100 || !m || m > 12 || !d || d > 31 || h > 23 || mi > 59 || se > 60) return -1;
	*t = days(y, m, d) * 86400 + h * 3600 + mi * 60 + se;
	for (i = 0; i < 2; i++) { when(*t - w.off, rule, &w); } *t -= w.off; return 0;
}
int date_main(int c, char **v)
{
	const char *a[3] = { NULL, NULL, NULL }, *rule; char b[80]; struct ts t; struct when w; struct stat64 st; u32 f = opts(&c, &v, "ud:s:r:RI", a), x; long r;
	rule = f & 1 ? "UTC0" : tzrule(b); sys(NR_clock_gettime, 0, &t); x = t.s;
	if (a[0] && readtime(a[0], rule, &x)) return fail(a[0], 22);
	if (a[2]) { if ((r = sys(NR_stat64, a[2], &st)) < 0) return fail(a[2], r); x = st.mt; }
	if (a[1]) { if (readtime(a[1], rule, &x)) return fail(a[1], 22); t.s = x; t.ns = 0; if ((r = sys(NR_clock_settime, 0, &t)) < 0) return fail("cannot set the time", r); }
	when(x, rule, &w);
	stamp(c && v[0][0] == '+' ? v[0] + 1 : f & 16 ? "%a, %d %b %Y %H:%M:%S %z" : f & 32 ? "%F" : "%a %b %e %H:%M:%S %Z %Y", x, &w); pc('\n');
	if (x < 1700000000 && !c && !a[0] && !a[2]) bad("the clock is not set yet: it needs the network, or date -s 'YYYY-MM-DD HH:MM'");
	return 0;
}
int timedatectl_main(int c, char **v)
{
	char b[80]; const char *rule; struct ts t; struct when w; long r; char *q;
	if (c > 1 && !strcmp(v[1], "list-timezones")) { zone(NULL, NULL); return 0; }
	if (c > 2 && !strcmp(v[1], "set-timezone")) {
		if (!(rule = zone(v[2], b))) { pf("%s is not a time zone here; timedatectl list-timezones shows them\n", v[2]); return 1; }
		r = strlen(v[2]); memcpy(FB, v[2], r); FB[r] = '\n'; return store("/etc/timezone", FB, r + 1) || (r = strlen(rule), b[r] = '\n', store("/etc/TZ", b, r + 1));
	}
	if (c > 2 && !strcmp(v[1], "set-time")) { char *a[] = { "date", "-s", v[2], NULL }; return run(a); }
	if (c > 1 && strcmp(v[1], "status")) return usage();
	rule = tzrule(b); sys(NR_clock_gettime, 0, &t); when(t.s, rule, &w);
	ps("               Local time: "); stamp("%a %F %T %Z", t.s, &w); when(t.s, "UTC0", &w); ps("\n           Universal time: "); stamp("%a %F %T UTC", t.s, &w);
	if ((r = load("/etc/timezone", FB, 60)) <= 0) memcpy(FB, "Etc/UTC", 8), r = 7; while (r && FB[r - 1] <= ' ') FB[--r] = 0;
	when(t.s, rule, &w); pf("\n                Time zone: %s (", FB); stamp("%Z, %z", t.s, &w);
	pf(")\nSystem clock synchronized: %s\n              NTP service: active\n", t.s > 1700000000 ? "yes" : "no"); return 0;
}
static void took(const char *n, u32 ms) { pf("%s\t%um%u.%03us\n", n, ms / 60000, ms / 1000 % 60, ms % 1000); }
int time_main(int c, char **v)
{ struct ts a, b; u32 t[4], t0[4]; int r; if (c < 2) return usage(); sys(NR_times, t0); sys(NR_clock_gettime, 1, &a); r = run(v + 1); sys(NR_clock_gettime, 1, &b); sys(NR_times, t); flush(); ofd = 2; pc('\n'); took("real", (u32)(b.s - a.s) * 1000 + ((int)b.ns - (int)a.ns) / 1000000); took("user", (t[2] - t0[2]) * 10); took("sys", (t[3] - t0[3]) * 10); flush(); ofd = 1; return r; }
int watch_main(int c, char **v)
{
	const char *a[1] = { "2" }; char *s[] = { "sh", "-c", NULL, NULL }, rb[80]; const char *rule = tzrule(rb); u32 f, l = 0, k, i; struct ts t; struct when w;
	f = opts(&c, &v, "n:t", a); if (!c) return usage();
	for (i = 0; i < (u32)c && l < 500; i++) { k = strlen(v[i]); if (l + k > 500) break; memcpy(FB + l, v[i], k); l += k; FB[l++] = ' '; } FB[l ? l - 1 : 0] = 0; s[2] = FB;
	for (;;) { sys(NR_clock_gettime, 0, &t); when(t.s, rule, &w); ps("\033[H\033[2J"); if (!(f & 2)) { pf("Every %ss: %s    ", a[0], FB); stamp("%a %b %e %T %Y", t.s, &w); ps("\n\n"); } if (run(s) == 130) return 0; { const char *e; u32 ms = num(a[0], &e) * 1000; if (*e == '.') ms += num(e + 1, NULL) * 100; nap(ms ? ms : 100); } }
}
/* ---- power ---- */
int reboot_main(int c, char **v)	/* reboot, poweroff, halt, shutdown */
{
	int i, off = me[0] != 'r', boot = 0;
	for (i = 1; i < c; i++) { if (!strcmp(v[i], "bootsel")) boot = 1; else if (!strcmp(v[i], "-r")) off = 0; else if (!strcmp(v[i], "-h") || !strcmp(v[i], "-P") || !strcmp(v[i], "-f") || !strcmp(v[i], "now") || !strcmp(v[i], "+0")) ; else return usage(); }
	ps(boot ? "Entering BOOTSEL mode: the board becomes a USB drive\n" : off ? "Powering off\n" : "Rebooting\n"); flush(); sys(NR_sync);
	if (off && !boot) return fail("poweroff", sys(NR_reboot, 0xfee1dead, 672274793, 0x4321fedc, NULL));
	return fail("reboot", sys(NR_reboot, 0xfee1dead, 672274793, boot ? 0xa1b2c3d4 : 0x01234567, "bootsel"));
}
int clear_main(int c, char **v) { (void)c; (void)v; ps(me[0] == 'r' ? "\033c" : "\033[H\033[2J\033[3J"); return 0; }
int true_main(int c, char **v) { (void)c; (void)v; return 0; }
int false_main(int c, char **v) { (void)c; (void)v; return 1; }
/* test: ! E, E -a E, E -o E over the simple forms */
static int __attribute__((noinline)) newer(const char *a, const char *b) { struct stat64 x, y; return sys(NR_stat64, a, &x) >= 0 && (sys(NR_stat64, b, &y) < 0 || x.mt > y.mt); }
static int __attribute__((noinline)) unary(int op, const char *f)
{
	struct stat64 st;
	if (op == 't') return !term(num(f, NULL), NULL);
	if (sys(op == 'L' || op == 'h' ? NR_lstat64 : NR_stat64, f, &st) < 0) return 1;
	switch (op) { case 'e': case 'r': case 'w': return 0; case 'd': return !ISDIR(st.mode); case 'f': return !ISREG(st.mode); case 's': return !st.size; case 'x': return !(st.mode & 0111); case 'L': case 'h': return !ISLNK(st.mode); case 'c': return !ISCHR(st.mode); }
	return 2;
}
static int test1(int c, char **v)	/* 0 yes, 1 no, 2 wrong */
{
	const char *o; int i;
	if (!c) return 1;
	for (i = 1; i + 1 < c; i++) if (!strcmp(v[i], "-o")) { int r = test1(i, v); return r != 1 ? r : test1(c - i - 1, v + i + 1); }
	for (i = 1; i + 1 < c; i++) if (!strcmp(v[i], "-a")) { int r = test1(i, v); return r ? r : test1(c - i - 1, v + i + 1); }
	if (!strcmp(v[0], "!") && c > 1) { int r = test1(c - 1, v + 1); return r > 1 ? r : !r; }
	if (c == 1) return !v[0][0];
	if (c == 2) {
		if ((o = v[0])[0] != '-' || !o[1] || o[2]) return 2;
		if (o[1] == 'n') return !v[1][0];
		if (o[1] == 'z') return !!v[1][0]; if (o[1] == 'v') return !env(v[1]);
		return unary(o[1], v[1]);
	}
	if (c == 3) {
		const char *a = v[0], *b = v[2]; int x, y; o = v[1];
		if (!strcmp(o, "=") || !strcmp(o, "==")) return !!strcmp(a, b);
		if (!strcmp(o, "!=")) return !strcmp(a, b);
		if (!strcmp(o, "<")) return !(strcmp(a, b) < 0);
		if (!strcmp(o, ">")) return !(strcmp(a, b) > 0);
		if (!strcmp(o, "-nt") || !strcmp(o, "-ot")) { if (o[1] == 'o') { const char *t = a; a = b; b = t; } return !newer(a, b); }
		x = *a == '-' ? -(int)num(a + 1, NULL) : (int)num(a, NULL); y = *b == '-' ? -(int)num(b + 1, NULL) : (int)num(b, NULL);
		if (o[0] != '-' || strlen(o) != 3) return 2;
		if (o[1] == 'e') return x != y;
		if (o[1] == 'n') return x == y;
		if (o[1] == 'l') return o[2] == 't' ? x >= y : x > y;
		if (o[1] == 'g') return o[2] == 't' ? x <= y : x < y;
	}
	return 2;
}
int matches(const char *re, const char *s);
static int test2(int c, char **v)	/* [[ .. ]]: && || ( ) and patterns; the shell leaves \1 \2 \3 for * ? [ in them */
{
	int i, d, r, k; for (k = 0; k < 2; k++) for (d = i = 0; i < c; i++) { if (!strcmp(v[i], "(")) d++; else if (!strcmp(v[i], ")")) d--; else if (!d && i && !strcmp(v[i], k ? "&&" : "||")) { r = test2(i, v); return r != !k ? r : test2(c - i - 1, v + i + 1); } }
	if (c > 1 && !strcmp(v[0], "!")) { r = test2(c - 1, v + 1); return r > 1 ? r : !r; }
	if (c > 2 && !strcmp(v[0], "(") && !strcmp(v[c - 1], ")")) return test2(c - 2, v + 1);
	if (c == 3) { if (!strcmp(v[1], "=~")) return matches(v[2], v[0]); if (!strcmp(v[1], "==") || !strcmp(v[1], "=")) return !fits(v[2], v[0]); if (!strcmp(v[1], "!=")) return fits(v[2], v[0]); }
	return test1(c, v);
}
int test_main(int c, char **v)
{
	int r, two = v[0][0] == '[' && v[0][1]; if (v[0][0] == '[') { if (strcmp(v[c - 1], two ? "]]" : "]")) return bad("missing ]") + 1; c--; }
	r = (two ? test2 : test1)(c - 1, v + 1); return r == 2 ? bad("cannot understand this condition") + 1 : r;
}
/* ---- about ---- */
int about_main(int c, char **v)
{
	(void)c; (void)v;
	ps("PicoLinux " VERSION " and PicoLyne, created by Andrei-Alexandru Staicu\nhttps://github.com/andrei-staicu/picolinux\n\n"
	   "Built on the Linux kernel by Linus Torvalds and its many authors (GPL-2.0), and on\npico-sdk, TinyUSB, lwIP, the CYW43 driver and Monocypher; their licenses are in the README.\n");
	return 0;
}
/* ---- neofetch ---- */
int neofetch_main(int c, char **v)
{
	static const char art[] =
		"      _________       \0" "   __|   (o)   |__    \0" "  o__|  _____  |__o   \0" "  o__| |     | |__o   \0" "  o__| |RP235| |__o   \0"
		"  o__| |0____| |__o   \0" "  o__|         |__o   \0" "  o__|  [###]  |__o   \0" "  o__|  [###]  |__o   \0" "  o__|_________|__o   \0" "                      \0" "                      \0";
	const char *a = art; char (*u)[65] = (void *)(scratch + 1024); struct ts t; u32 tot, fr; int i; struct { u32 type, bs; u64 blocks, bfree, bavail, files, ffree; u32 f[2], nl, frs, fl, sp[4]; } s; const struct applet *p; (void)c; (void)v;
	sys(NR_uname, u); load("/proc/meminfo", FB, 1024); tot = mem("MemTotal"); fr = mem("MemFree"); sys(NR_clock_gettime, 1, &t);
	for (i = 0; i < 12; i++, a += strlen(a) + 1) {
		pf("\033[1;32m%s\033[0m", a);
		#define L(k) "\033[1;32m" k "\033[0m: "
		if (i == 0) pf("\033[1;32mroot\033[0m@\033[1;32m%s\033[0m", u[1]);
		if (i == 1) { u32 k = 5 + strlen(u[1]); while (k--) pc('-'); }
		if (i == 2) pf(L("OS") "PicoLinux " VERSION " %s", u[4]);
		if (i == 3) ps(L("Host") "Raspberry Pi Pico 2 W");
		if (i == 4) pf(L("Kernel") "%s", u[2]);
		if (i == 5) pf(L("Uptime") "%u hours, %u mins", (u32)t.s / 3600, (u32)t.s / 60 % 60);
		if (i == 6) { u32 k = 0; for (p = applets; p->name; p++) k++; pf(L("Commands") "%u, all built in", k); }
		if (i == 7) ps(L("CPU") "RP2350, Cortex-M33 @ 150 MHz");
		if (i == 8) pf(L("Memory") "%uKiB / %uKiB", tot - fr, tot);
		if (i == 9 && sys(NR_statfs64, "/data", 88, &s) >= 0) pf(L("Disk") "%uKiB / %uKiB", (u32)(s.blocks - s.bfree) * (s.bs / 1024), (u32)s.blocks * (s.bs / 1024));
		if (i == 10) ps(L("Author") "Andrei-Alexandru Staicu"); if (i == 11) for (tot = 0; tot < 8; tot++) pf("\033[4%um   ", tot);
		ps("\033[0m\n");
	}
	return 0;
}
#include "logbook.c"
#include "news.c"
