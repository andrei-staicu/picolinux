/* PID 1: mounts, /etc, network settings, the USB shell, SSH sessions, /etc/rc.local, services and the timetable
 * of `crontab`. All in one, because every process of its own would cost 8 KB. */
#include "pico.h"
#include "../kernel/shm.h"
#define mbx ((struct shm *)SHM_ADDR)	/* no MMU: the mailbox is directly visible */
static char *const envp[] = { "PATH=/usr/local/bin:/bin", "HOME=/root", "USER=root", "SHELL=/bin/sh", "TERM=xterm-256color", NULL };

static const char kmsg[] = "/dev/kmsg";	/* what programs in the background print goes to the kernel's log: see dmesg */
static int spawn(const char *tty, int raw, char *const *argv)
{
	int pid = vfork(), fd, i; u32 none[2] = { 0, 0 };
	if (pid) return pid;
	sys(NR_setsid);
	for (i = 0; i < 3; i++) sys(NR_close, i);
	if (tty == kmsg) sys(NR_open, "/dev/null", 0, 0), fd = sys(NR_open, tty, 1, 0);
	else fd = sys(NR_open, tty, 2, 0);	/* becomes the controlling tty */
	sys(NR_dup2, fd, 1); sys(NR_dup2, fd, 2);
	if (raw) { struct termios t; sys(NR_ioctl, 0, 0x5401, &t); t.i = t.o = t.l = 0; t.cc[6] = 1; t.cc[5] = 0; sys(NR_ioctl, 0, 0x5402, &t); }
	if (sys(NR_chdir, "/root") < 0) sys(NR_chdir, "/");
	sys(NR_sigprocmask, 2, none, 0, 8);
	sys(NR_execve, "/bin/sh", argv, envp);
	sys(NR_exit, 127);
	return -1;
}
static int spare(const char *path)	/* has contents? */
{ struct stat64 st; return sys(NR_stat64, path, &st) >= 0 && st.size > 0; }
/* /etc and /root live in flash. The first start fills /etc from /usr/share/etc; os-release comes last, so a
 * power cut in the middle only means that it is done again. */
static void __attribute__((noinline)) storage(void)
{
	char b[512], name[NAMELEN] = "", from[24 + NAMELEN] = "/usr/share/etc/", to[16 + NAMELEN] = "/data/etc/"; struct stat64 st;
	int r = sys(NR_mount, "mtd:data", "/data", "jffs2", 0x400, 0);	/* noatime */
	if (r < 0) {
		ps("Preparing /data for first use (up to half a minute)...\n"); flush();
		if (pico("format", NULL, 0) < 0 || (r = sys(NR_mount, "mtd:data", "/data", "jffs2", 0x400, 0)) < 0) { fail("/data", r); return; }
	}
	if (load("/data/.update", b, 25) >= 24) { b[24] = 0; pf(strcmp(b + 8, VERSION) ? "The update to %s did not take place.\n" : "This is the new version, %s.\n", b + 8); flush(); }	/* what `update` had left for the boot stage */
	sys(NR_unlink, "/data/.update");
	if (sys(NR_stat64, "/data/.restored", &st) >= 0 || sys(NR_stat64, "/data/.restore", &st) >= 0) {	/* what `restore` has unpacked and checked; when the power fails here, the next start goes on */
		static char *const a[] = { "sh", "-c", "rm -rf /data/.restore; cd /data/.restored || exit; echo Putting the backup in its place..; for i in * .[!.]*; do [ -e \"$i\" ] && { rm -rf \"/data/$i\"; mv \"$i\" /data/; }; done; cd /data; rm -rf .restored; sync; echo The files of the backup are back.", NULL };
		if (!(r = vfork())) { sys(NR_execve, "/bin/sh", a, envp); sys(NR_exit, 127); } if (r > 0) while (sys(NR_wait4, r, 0, 0, 0) == -4) ;
	}
	sys(NR_mkdir, "/data/etc", 0755); sys(NR_mkdir, "/data/root", 0700); sys(NR_mkdir, "/data/home", 0755);
	if (sys(NR_mkdir, "/data/local", 0755) >= 0) sys(NR_mkdir, "/data/local/bin", 0755);
	/* a new version of the system may bring new files, but leaves alone what is there */
	if (sys(NR_lstat64, "/data/etc/os-release", &st) < 0 || load("/data/etc/.version", b, 16) <= 0 || strcmp(b, VERSION)) {
		while (nextname("/usr/share/etc", NULL, name, name) > 0) {
			u32 l = strlen(name) + 1; long n; memcpy(from + 15, name, l); memcpy(to + 10, name, l);
			if (sys(NR_lstat64, to, &st) < 0 && (n = load(from, b, 512)) >= 0) { store(to, b, n); sys(NR_chmod, to, name[0] == 'r' ? 0755 : 0644); }	/* rc.local */
		}
		sys(NR_symlink, "/usr/share/os-release", "/data/etc/os-release");	/* this one belongs to the system, as elsewhere */
		sys(NR_mkdir, "/data/etc/init.d", 0755); store("/data/etc/.version", VERSION, strlen(VERSION));
	}
	sys(NR_mount, "/data/etc", "/etc", NULL, 0x1000, 0); sys(NR_mount, "/data/root", "/root", NULL, 0x1000, 0); sys(NR_mount, "/data/home", "/home", NULL, 0x1000, 0);
}
static void network(void)
{
	char b[176]; int n;
	memcpy(b, "host ", 6);
	if ((n = load("/etc/hostname", b + 5, 24)) > 0) { while (n && b[4 + n] <= ' ') n--; b[5 + n] = 0; sys(NR_sethostname, b + 5, n); pico(b, NULL, 0); }
	if ((n = sys(NR_open, "/dev/urandom", 2, 0)) >= 0) {	/* the kernel's random numbers begin with some from the hardware */
		struct { int bits, size; char d[64]; } e = { 256, 64 }; if (pico("newkey", b, 65) >= 64) memcpy(e.d, b, 64), sys(NR_ioctl, n, 0x40085203, &e);
		sys(NR_close, n);
	}
	if (mbx->safe) return;
	if (spare("/etc/firewall")) { static char *const fw[] = { "firewall", "load", NULL }; if (run(fw)) mbx->rules = FW_SHUT; }	/* before anybody can come in; when it goes wrong, nobody does */
	memcpy(b, "key ", 5);
	if (!spare("/etc/ssh_host_key") && pico("newkey", b, 65) >= 0) store("/etc/ssh_host_key", b, 64);
	memcpy(b, "key ", 5); if ((n = load("/etc/ssh_host_key", b + 4, 65)) == 64) pico(b, NULL, 0);
	memcpy(b, "pwhash ", 8); if ((n = load("/etc/ssh_password", b + 7, 97)) == 96) pico(b, NULL, 0);
	if ((n = sys(NR_open, "/etc/ssh_keys", 0, 0)) >= 0) {
		memcpy(b, "sshkey 0 ", 10);
		for (; sys(NR_read, n, b + 9, KEYREC) == KEYREC; b[7]++) b[73] = b[74] == '!' ? '!' : 0, b[74] = 0, pico(b, NULL, 0);	/* ! means that a command follows, see sshkey */
		sys(NR_close, n);
	}
	memcpy(b, "country ", 9); if (load("/etc/country", b + 8, 3) == 2) pico(b, NULL, 0);
	memcpy(b, "join\n", 6); if ((n = load("/etc/wifi", b + 5, 100)) > 0) pico(b, NULL, 0);
	memcpy(b, "webhash ", 9); if (load("/etc/web_password", b + 8, 65) == 64) pico(b, NULL, 0);
	if (spare("/etc/web")) pico("web 1", NULL, 0);
	memset(b, 0, sizeof b);
}
/* A terminal has gone: everything that was started there hears of it, also programs in the background and those
 * that a program has put aside. nohup makes one stay. */
static void __attribute__((noinline)) hangup(int sid)
{
	char d[256]; long r, o; int fd = sys(NR_open, "/proc", 0, 0);
	while ((r = sys(NR_getdents64, fd, d, sizeof d)) > 0) for (o = 0; o < r; ) { struct dirent64 *e = (void *)(d + o); int pid = num(e->name, NULL); o += e->reclen; if (pid > 1 && sys(147, pid) == sid) sys(NR_kill, pid, 1), sys(NR_kill, pid, 18); }
	sys(NR_close, fd);
}
/* ---- services: every executable file in /etc/init.d ---- */
static u32 uptime(void) { struct ts t; sys(NR_clock_gettime, 1, &t); return t.s; }
static void __attribute__((noinline)) enabled(void)	/* those that start with the board */
{
	char name[NAMELEN] = "", path[16 + NAMELEN] = "/etc/init.d/"; struct stat64 st; struct svc *s = mbx->svc;
	while (s < mbx->svc + NSVC && nextname("/etc/init.d", NULL, name, name) > 0) {
		u32 l = strlen(name) + 1; memcpy(path + 12, name, l);
		if (l <= sizeof s->name && sys(NR_stat64, path, &st) >= 0 && ISREG(st.mode) && st.mode & 0111) memcpy(s->name, name, l), s->want = 1, s++;
	}
}
static u32 __attribute__((noinline)) services(void)	/* starts and stops what is due; seconds until the next look, or 0 */
{
	struct svc *s; u32 next = 0, now = uptime();
	for (s = mbx->svc; s < mbx->svc + NSVC; s++) {
		if (!s->want && s->pid) sys(NR_kill, -s->pid, now - s->since > 5 ? 9 : 15), next = 1;	/* since: the order to stop */
		if (s->want && !s->pid && s->name[0]) {	/* one that failed waits 1, 2, 4, .. 64 seconds */
			u32 wait = s->fails ? 1u << (s->fails - 1) : 0, gone = now - s->since;
			if (gone < wait) { if (!next || wait - gone < next) next = wait - gone; continue; }
			char path[34] = "/etc/init.d/", *a[] = { "sh", path, "start", NULL }; memcpy(path + 12, s->name, sizeof s->name); path[32] = 0;
			s->pid = spawn(kmsg, 0, a); s->since = now; if (s->pid < 0) s->pid = 0, s->want = 0;
		}
	}
	return next;
}
static void ended(int pid, int st)
{
	struct svc *s; u32 now = uptime();
	for (s = mbx->svc; s < mbx->svc + NSVC; s++) if (s->pid == pid) {
		s->pid = 0; s->sig = st & 127; s->code = st >> 8;
		if (!st) s->want = 0;	/* it has done its work */
		s->fails = !st || !s->want ? 0 : now - s->since > 60 ? 1 : s->fails < 7 ? s->fails + 1 : 7; s->since = now;
	}
}
/* ---- /etc/crontabs/root: minute hour day month weekday command ---- */
static int part(const char **p, u32 x, u32 lo, u32 hi, const char *names)	/* does x fit a list such as 1,5-10,* /15 or mon-fri? */
{
	const char *q = *p; int hit = 0;
	for (;;) {
		u32 a = lo, b = hi, step = 1, i; int k;
		if (*q == '*') q++;
		else for (k = 0; k < 2; k++) {
			for (i = 0; names && names[3 * i] && ((q[0] | 32) != names[3 * i] || (q[1] | 32) != names[3 * i + 1] || (q[2] | 32) != names[3 * i + 2]); i++) ;
			if (names && names[3 * i]) i += lo, q += 3; else if (*q >= '0' && *q <= '9') i = num(q, &q); else return -1;
			if (!k) a = b = i; else b = i || lo || !names || !a ? i : 7;	/* mon-sun */
			if (k || *q != '-') { if (!k && *q == '/') b = hi; break; }
			q++;
		}
		if (*q == '/') step = num(q + 1, &q);
		if (step && ((x >= a && x <= b && !((x - a) % step)) || (names && lo == 0 && x == 0 && b == 7 && a <= 7 && !((7 - a) % step)))) hit = 1;
		if (*q != ',') break;
		q++;
	}
	if (*q != ' ' && *q != '\t') return -1;
	while (*q == ' ' || *q == '\t') q++;
	*p = q; return hit;
}
static int due(const char **p, const struct when *w, int boot)
{
	static const char at[] = "hourly\0000 * * * * \0daily\0000 0 * * * \0midnight\0000 0 * * * \0weekly\0000 0 * * 0 \0monthly\0000 0 1 * * \0yearly\0000 0 1 1 * \0";
	const char *q = *p, *r, *e; int m[5], i, day = 0, week = 0;
	while (*q == ' ' || *q == '\t') q++;
	if (*q == '@') {
		u32 l; for (l = 0; q[l] && q[l] != ' ' && q[l] != '\t'; l++) ; for (e = q + l; *e == ' ' || *e == '\t'; e++) ; *p = e;
		if (boot) return l == 7 && !strncmp(q, "@reboot", 7);
		for (r = at; *r; r += strlen(r) + 1, r += strlen(r) + 1) if (strlen(r) == l - 1 && !strncmp(r, q + 1, l - 1)) { r += l; e = *p; i = due(&r, w, 0); *p = e; return i; }
		return 0;
	}
	if (boot || !((*q >= '0' && *q <= '9') || *q == '*')) return 0;
	for (i = 0; i < 5; i++) {
		if (i == 2) day = *q != '*';
		if (i == 4) week = *q != '*';
		if ((m[i] = part(&q, i == 0 ? w->mi : i == 1 ? w->h : i == 2 ? w->d : i == 3 ? w->mo : w->wd, i == 2 || i == 3, i == 0 ? 59 : i == 1 ? 23 : i == 2 ? 31 : i == 3 ? 12 : 7,
			i == 3 ? "janfebmaraprmayjunjulaugsepoctnovdec" : i == 4 ? "sunmontuewedthufrisat" : NULL)) < 0) return 0;
	}
	*p = q; return m[0] && m[1] && m[3] && (day && week ? m[2] || m[4] : m[2] && m[4]);	/* two kinds of day: either will do */
}
static void __attribute__((noinline)) timetable(u32 t, int boot)
{
	char l[256], rule[80]; struct when w; int fd = sys(NR_open, "/etc/crontabs/root", 0, 0); u32 n = 0; long r; char *a[] = { "sh", "-c", NULL, NULL };
	if (fd < 0) return;
	when(t, tzrule(rule), &w);
	while ((r = sys(NR_read, fd, l + n, 255 - n)) > 0 || n) {	/* line by line; what is longer than the buffer is left out */
		u32 e, i, k; if (r > 0) n += r;
		for (e = 0; e < n && l[e] != '\n'; e++) ;
		if (e == n && e < 255 && r > 0) continue;
		l[e] = 0; { const char *q = l; if (due(&q, &w, boot)) {
			char *d = (char *)q, *x = d; for (; *x; x++) { if (x[0] == '\\' && x[1] == '%') x++; *d++ = *x; } *d = 0;	/* \% is a % */
			a[2] = (char *)q; spawn(kmsg, 0, a); } }
		if (e == 255) { char ch; while (sys(NR_read, fd, &ch, 1) == 1 && ch != '\n') ; n = 0; continue; }
		k = e < n ? e + 1 : n; for (i = k; i < n; i++) l[i - k] = l[i];
		n -= k;
	}
	sys(NR_close, fd);
}
int init_main(int c, char **v)
{
	int pid, st, i, con = 0, spid[NSLOT] = { 0 }; struct ts t, out; u32 last = 0, next, minute, set[2] = { 1 << (17 - 1) | 1 << (10 - 1) | 1, 0 };	/* SIGCHLD, SIGUSR1, SIGHUP */
	static char *shell[] = { "-sh", NULL }, *local[] = { "sh", "/etc/rc.local", NULL };
	(void)c; (void)v;
	if (sys(NR_getpid) != 1) return fail("init", 1);
	sys(NR_mount, "proc", "/proc", "proc", 0, 0); sys(NR_mount, "mtd:share", "/usr/share", "romfs", 1, 0);
	sys(NR_mount, "tmp", "/tmp", "ramfs", 0, 0); sys(NR_chmod, "/tmp", 01777);
	sys(NR_sigprocmask, 2, set, 0, 8);
	sys(NR_syslog, 8, 0, 3);	/* keep kernel chatter in dmesg */
	{ char b[8]; pico("mailbox", b, sizeof b); } storage(); network();
	if (mbx->safe) ps("\nSafe mode: the board restarted three times after errors, so the network and rc.local are off.\ndmesg tells why; reboot tries again.\n");
	flush();
	if (!mbx->safe) { if (spare("/etc/rc.local")) spawn(kmsg, 0, local); enabled(); timetable(0, 1); }
	for (;;) {
		while ((pid = sys(NR_wait4, -1, &st, 1, 0)) > 0) {
			if (pid == con) { con = 0; nap(200); }
			ended(pid, st);
			for (i = 0; i < NSLOT; i++) if (pid == spid[i]) {
				spid[i] = 0; mbx->sess[i].status = st & 127 ? 128 + (st & 127) : st >> 8 & 255; mbx->sess[i].st = 3; RING_CORE1();
			}
		}
		if (mbx->attached && !con) con = spawn("/dev/hvc0", 0, shell);
		if (!mbx->attached && con) sys(NR_kill, -con, 1);
		for (i = 0; i < NSLOT; i++) {
			struct sess *s = &mbx->sess[i];
			if (s->st == 1 && !s->hup) {
				char tty[] = "/dev/hvc1", *cmd[] = { "sh", "-c", s->cmd, NULL }; tty[8] += i;
				spid[i] = spawn(tty, !s->tty, s->cmd[0] ? cmd : shell);
				if (spid[i] > 0) s->pid = spid[i], s->st = 2; else spid[i] = 0, s->status = 126, s->st = 3;
				RING_CORE1();
			} else if (s->hup) {
				s->hup = 0;
				if (spid[i]) hangup(spid[i]), sys(NR_kill, -spid[i], 9); else if (s->st) s->st = 3, RING_CORE1();
			}
		}
		if (mbx->epoch) { t.s = mbx->epoch; t.ns = 0; mbx->epoch = 0; sys(NR_clock_settime, 0, &t); }
		next = services();
		if (!mbx->safe && spare("/etc/crontabs/root")) {
			sys(NR_clock_gettime, 0, &t); minute = (u32)t.s / 60;
			if (last && minute != last) { if (minute - last > 3) last = minute - 1; while (last != minute) timetable(++last * 60, 0); } else last = minute;
			sys(NR_clock_gettime, 0, &t); minute = 60 - (u32)t.s % 60; if (!next || minute < next) next = minute;
		} else last = 0;
		out.s = next; out.ns = 0; sys(NR_sigtimedwait, set, 0, next ? &out : NULL, 8);
	}
}
