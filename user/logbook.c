/* logbook: writes down how the board is, and what programs cost, so that a mistake can be found later.
 * Everything stays in /data/log on the board; `logbook report` prints what one can give to somebody else.
 *
 *   S EPOCH UPTIME FREE LARGEST LOAD TEMPERATURE SIGNAL TASKS      how it was at that moment
 *   E EPOCH UPTIME TEXT                                            what the kernel said
 *   R EPOCH UPTIME MS USER SYS KB STATUS COMMAND                   what a program cost
 */
#define LOG "/data/log/logbook"
#define LOGMAX 32768			/* then the file becomes logbook.1, and the older half goes */
struct sample { u32 when, up, v[6]; };	/* free KB, largest piece KB, load * 100, temperature * 10, -signal, tasks */
int centi(void);

static u32 largest(void)		/* the largest piece of memory in one place, KB */
{
	const char *p; u32 k, r = 0;
	if (load("/proc/buddyinfo", FB, 512) <= 0 || !(p = strstr(FB, "Normal"))) return 0;
	for (p += 6, k = 4; *p && *p != '\n'; k *= 2) {
		while (*p == ' ') p++;
		if (*p < '0' || *p > '9') break;
		if (num(p, &p)) r = k;
	}
	return r;
}
static u32 cached;			/* what /tmp and the like keep for good */
static u32 freekb(void)			/* with what the cache of files gives back when somebody needs it */
{ u32 c, f; if (load("/proc/meminfo", FB, 256) <= 0) return 0; f = mem("MemFree"); c = mem("\nCached"); return c > cached ? f + c - cached : f; }
static void clocks(u32 *when_, u32 *up)
{
	struct ts t;
	sys(NR_clock_gettime, 0, &t); *when_ = t.s;
	sys(NR_clock_gettime, 1, &t); *up = t.s;
}
static void take(struct sample *s)
{
	const char *p; int t = centi();
	clocks(&s->when, &s->up);
	s->v[0] = freekb();
	s->v[1] = largest();
	if (load("/proc/loadavg", FB, 128) > 0) {
		s->v[2] = num(FB, &p) * 100; s->v[2] += num(p + 1, NULL);
		p = strchr(FB, '/'); s->v[5] = p ? num(p + 1, NULL) : 0;
	}
	s->v[3] = t < 0 ? 0 : t / 10;
	s->v[4] = pico("net", FB, 768) >= 0 && (p = strstr(FB, "signal: -")) ? num(p + 9, NULL) : 0;
}
static int openlog(void)
{
	struct stat64 st;
	sys(NR_mkdir, "/data/log", 0755);
	if (sys(NR_stat64, LOG, &st) >= 0 && st.size > LOGMAX) sys(NR_rename, LOG, LOG ".1");
	return sys(NR_open, LOG, 02001 | 0100, 0644);	/* at its end */
}
static int line_(char kind, const char *fmt_text)	/* the head of a line, and a text; the caller may print more before `endline` */
{
	u32 w, u; int fd = openlog();
	if (fd < 0) return fd;
	flush(); ofd = fd; clocks(&w, &u); pf("%c %u %u ", kind, w, u); if (fmt_text) ps(fmt_text);
	return fd;
}
static void endline(int fd) { pc('\n'); flush(); ofd = 1; sys(NR_close, fd); }

/* what is worth remembering of all that the kernel says */
static int matters(const char *p)
{
	static const char w[] = ": fault \0kernel fault\0last restart\0ut of memory\0Killed\0rror\0CRC\0WARNING\0BUG\0stopped\0"; const char *k;
	for (k = w; *k; k += strlen(k) + 1) if (strstr(p, k)) return 1;
	return 0;
}
static void messages(int fd, int keep)
{
	char b[400]; long r; char *p, *e; int f;
	while ((r = sys(NR_read, fd, b, sizeof b - 1)) > 0 || r == -32) {
		if (r < 0 || !keep) continue;
		b[r] = 0;
		if (!(p = strchr(b, ';')) || !(e = strchr(p, '\n'))) continue;
		*e = 0;
		if (matters(++p) && (f = line_('E', p)) >= 0) endline(f);
	}
}
static int record_(u32 every)	/* the service itself */
{
	struct sample s; struct ts t; int k = sys(NR_open, "/dev/kmsg", 04000, 0), fd, i;
	if ((fd = line_('E', "the logbook begins, PicoLinux " VERSION)) < 0) return fail(LOG, fd);
	endline(fd);
	sys(NR_clock_gettime, 1, &t);
	if (k >= 0) messages(k, t.s < 120);	/* those of the start, when this is the start */
	for (;;) {
		if (k >= 0) messages(k, 1);
		take(&s);
		if ((fd = line_('S', NULL)) >= 0) { for (i = 0; i < 6; i++) pf(i ? " %u" : "%u", s.v[i]); endline(fd); }
		for (i = every; i > 0; i -= 5) { nap(i < 5 ? i * 1000 : 5000); if (k >= 0) messages(k, 1); }
	}
}

/* a program, watched until it ends: how long, and how much memory was gone at the worst moment */
static int watched(char **v)
{
	struct ts a, b; u32 t0[4], t[4], was, low, ms, f; int pid, st = 0, r, fd, i; char path[120]; volatile long err = 0; const char *n;
	n = whereis(v[0], path); if (load("/proc/meminfo", FB, 256) > 0) cached = mem("\nCached");
	was = low = freekb(); flush();
	sys(NR_times, t0); sys(NR_clock_gettime, 1, &a);
	if (!(pid = vfork())) { err = sys(NR_execve, n, v, environ); sys(NR_exit, 127); }
	if (pid < 0) return fail("vfork", pid);
	if (err) { sys(NR_wait4, pid, &st, 0, 0); return fail(v[0], err); }
	{ u32 sa[5] = { 1 }; sys(NR_sigaction, 2, sa, 0, 8); }	/* Ctrl-C is for the program */
	for (i = 0; (r = sys(NR_wait4, pid, &st, 1, 0)) == 0 || r == -4; i++) {
		if ((f = freekb()) < low) low = f;
		nap(i < 50 ? 10 : 50);
	}
	sys(NR_clock_gettime, 1, &b); sys(NR_times, t);
	ms = (u32)(b.s - a.s) * 1000 + ((int)b.ns - (int)a.ns) / 1000000;
	st = st & 127 ? 128 + (st & 127) : st >> 8 & 255;
	if ((fd = line_('R', NULL)) >= 0) {
		pf("%u %u %u %u %d", ms, (t[2] - t0[2]) * 10, (t[3] - t0[3]) * 10, was - low, st);
		for (i = 0; v[i] && i < 6; i++) pf(" %s", v[i]);
		endline(fd);
	}
	flush(); ofd = 2;
	pf("\n%u.%03u s, %u KB of memory at the worst moment, %u KB were left", ms / 1000, ms % 1000, was - low, low);
	if (st) pf(", ended with %d", st);
	pc('\n'); flush(); ofd = 1;
	return st;
}

/* reading it again */
static const char titles[] = "free memory\0largest piece\0load\0temperature\0signal\0tasks\0", units[] = "KB\0KB\0\0C\0dBm\0\0";
static const char *nth(const char *p, int n) { while (n--) p += strlen(p) + 1; return p; }
static void shown(int i, u32 x) { if (i == 4) pf("-%u", x); else if (i == 3) pf("%u.%u", x / 10, x % 10); else if (i == 2) pf("%u.%02u", x / 100, x % 100); else pf("%u", x); }
static void moment(const char *p) { struct when w; char rb[80]; u32 t = num(p, NULL); if (t < 1700000000) { ps("(no clock yet)     "); return; } when(t, tzrule(rb), &w); stamp("%F %T", t, &w); }
static int each_(void (*f)(char *, void *), void *a)	/* all lines, the older file first */
{
	int n = 0, i, fd; char *b, *p, *e; u32 len, room;
	for (i = 0; i < 2; i++) {
		if ((fd = sys(NR_open, i ? LOG : LOG ".1", 0, 0)) < 0) continue;
		b = readall(fd, &len, &room); sys(NR_close, fd);
		if (!b) return fail(LOG, 12), -1;
		for (p = b; (e = strchr(p, '\n')); p = e + 1) { *e = 0; if (p[0] && p[1] == ' ') f(p, a), n++; }
		sys(NR_munmap, b, room);
	}
	return n;
}
struct sums { u32 n, lo[6], hi[6], events, last, tail; u64 all[6]; };
static void sum_(char *p, void *a)
{
	struct sums *s = a; int i; const char *q = p + 2;
	if (*p == 'E') s->events++;
	if (*p != 'S') return;
	q = skip(q, 2);
	for (i = 0; i < 6; i++) {
		u32 x = num(q, &q); while (*q == ' ') q++;
		if (!s->n || x < s->lo[i]) s->lo[i] = x;
		if (!s->n || x > s->hi[i]) s->hi[i] = x;
		s->all[i] += x;
	}
	s->n++;
}
static void say_event(char *p, void *a) { (void)a; if (*p == 'E') { moment(p + 2); pf("  %s\n", skip(p, 3)); } }
static void say_run(char *p, void *a)
{
	const char *q; u32 x[5]; int i; (void)a; if (*p != 'R') return;
	moment(p + 2); q = skip(p, 3); for (i = 0; i < 5; i++) { x[i] = num(q, &q); while (*q == ' ') q++; }
	pf("  %6u.%03u s  user %u.%02u  sys %u.%02u  %4u KB  %s", x[0] / 1000, x[0] % 1000, x[1] / 1000, x[1] % 1000 / 10, x[2] / 1000, x[2] % 1000 / 10, x[3], q);
	if (x[4]) pf("  (ended with %u)", x[4]);
	pc('\n');
}
static void say_csv(char *p, void *a)
{
	const char *q; int i; (void)a; if (*p != 'S') return;
	q = p + 2; for (i = 0; i < 8; i++) { u32 x = num(q, &q); while (*q == ' ') q++; if (i) pc(','); if (i < 2) pf("%u", x); else shown(i - 2, x); }
	pc('\n');
}
static int summary(void)
{
	struct sums s; int i; memset(&s, 0, sizeof s);
	if (each_(sum_, &s) < 0) return 1;
	if (!s.n && !s.events) { ps("nothing is written down yet: logbook on\n"); return 0; }
	if (s.n) {
		pf("%u samples         lowest   average   highest\n", s.n);
		for (i = 0; i < 6; i++) {
			u32 v[3]; int k; v[0] = i == 4 ? s.hi[i] : s.lo[i]; v[1] = (u32)s.all[i] / s.n; v[2] = i == 4 ? s.lo[i] : s.hi[i];
			pf("%-14s", nth(titles, i));
			for (k = 0; k < 3; k++) { u32 x = v[k], w = 1; if (i == 3) w = 3, x /= 10; if (i == 2) w = 4, x /= 100; if (i == 4) w = 2; while (x > 9) x /= 10, w++; while (w++ < 10) pc(' '); shown(i, v[k]); }
			pf("  %s\n", nth(units, i));
		}
	}
	if (s.events) { ps("\nwhat happened:\n"); each_(say_event, NULL); }
	return 0;
}
static int report(void)		/* for somebody else: no names, no addresses, no serial number */
{
	struct ts t; char *q; sys(NR_clock_gettime, 1, &t);
	pf("PicoLinux %s, up for %u min\n", VERSION, (u32)t.s / 60);
	if (load("/proc/version", FB, 300) > 0) { if ((q = strstr(FB, " ("))) *q = 0; pf("%s\n", FB); }
	pf("free now: %u KB, largest piece ", freekb()); pf("%u KB\n\n", largest());
	summary(); ps("\nprograms that were measured:\n"); each_(say_run, NULL); return 0;
}
/* The same, shorter, as an address that opens a new issue on GitHub with everything filled in. It is opened on a
 * computer, by the person, who sees there what is in it and sends it or not. only: nothing but the address */
#define ISSUE "https://github.com/andrei-staicu/picolinux/issues/new?title=On%20" VERSION "%3A%20&body="
static void encoded(const char *p, long n)
{
	static const char hex[] = "0123456789ABCDEF";
	for (; n-- > 0; p++) {
		u8 c = *p;
		if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '-' || c == '.' || c == '_') pc(c);
		else if (c == ' ') pc('+');
		else { pc('%'); pc(hex[c >> 4]); pc(hex[c & 15]); }
	}
}
static int issue(int only)
{
	static const char name[] = "/tmp/.issue", head[] = "What I did, and what happened:\n\n\n\nWhat I expected:\n\n\n\n```\n"; struct ts t; char b[256]; long r, all = 0; int fd = sys(NR_open, name, 01102, 0600);
	if (fd < 0) return fail(name, fd);
	flush(); ofd = fd; sys(NR_clock_gettime, 1, &t); pf("PicoLinux %s, up for %u min, %u KB free, largest piece ", VERSION, (u32)t.s / 60, freekb()); pf("%u KB\n", largest()); summary(); flush(); ofd = 1;
	if (!only) {
		ps("This is what the report says. Look through it; nothing is sent from here.\n\n"); sys(NR_lseek, fd, 0, 0);
		while ((r = sys(NR_read, fd, b, sizeof b)) > 0) { long i; for (i = 0; i < r; i++) pc(b[i]); }
		ps("\nOpen this address on a computer: an issue on GitHub, filled in. You add what happened, and press the button there.\nOr on that computer, in one go:  open \"$(ssh root@pico.local logbook issue -u)\"   (Linux: xdg-open)\n\n");
	}
	ps(ISSUE); encoded(head, sizeof head - 1); sys(NR_lseek, fd, 0, 0);
	while (all < 1800 && (r = sys(NR_read, fd, b, sizeof b)) > 0) encoded(b, r), all += r;	/* GitHub takes some 8000 characters */
	encoded("\n```\n", 5); pc('\n'); flush(); sys(NR_close, fd); sys(NR_unlink, name); return 0;
}
int logbook_main(int c, char **v)
{
	const char *k = c > 1 ? v[1] : "show"; int r; char *sv[] = { "service", "logbook", "restart", NULL };
	if (!strcmp(k, "show")) return summary();
	if (!strcmp(k, "report")) return report();
	if (!strcmp(k, "issue")) return issue(c > 2 && !strcmp(v[2], "-u"));
	if (!strcmp(k, "runs")) return each_(say_run, NULL) < 0;
	if (!strcmp(k, "csv")) { ps("time,uptime,free_kb,largest_kb,load,temperature,signal_dbm,tasks\n"); return each_(say_csv, NULL) < 0; }
	if (!strcmp(k, "run") && c > 2) return watched(v + 2);
	if (!strcmp(k, "record")) return record_(c > 2 ? num(v[2], NULL) : 60);
	if (!strcmp(k, "clear")) { sys(NR_unlink, LOG ".1"); r = sys(NR_unlink, LOG); return r < 0 && r != -2 ? fail(LOG, r) : 0; }
	if (!strcmp(k, "on")) {
		u32 s = c > 2 ? num(v[2], NULL) : 60; int fd; if (s < 5 || s > 86400) return bad("from 5 seconds to a day");
		sys(NR_mkdir, "/etc/init.d", 0755); if ((fd = sys(NR_open, "/etc/init.d/logbook", 01101, 0755)) < 0) return fail("/etc/init.d/logbook", fd);
		flush(); ofd = fd; pf("#!/bin/sh\n# made by `logbook on`; `logbook off` ends it\nexec logbook record %u\n", s); flush(); ofd = 1; sys(NR_close, fd); sys(NR_chmod, "/etc/init.d/logbook", 0755);
		if ((r = run(sv))) return r;
		pf("written down every %u seconds, also after a restart; `logbook` shows it\n", s); return 0;
	}
	if (!strcmp(k, "off")) { sv[2] = "stop"; run(sv); r = sys(NR_unlink, "/etc/init.d/logbook"); return r < 0 && r != -2 ? fail("/etc/init.d/logbook", r) : 0; }
	return usage();
}
