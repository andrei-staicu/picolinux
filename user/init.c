/* PID 1: mounts, /etc, network settings, the USB shell, SSH sessions, /etc/rc.local. */
#include "pico.h"
#include "../kernel/shm.h"
#define mbx ((struct shm *)SHM_ADDR)	/* no MMU: the mailbox is directly visible */
static char *const envp[] = { "PATH=/usr/local/bin:/bin", "HOME=/root", "USER=root", "SHELL=/bin/sh", "TERM=xterm-256color", NULL };

static int spawn(const char *tty, int raw, char *const *argv)
{
	int pid = vfork(), fd, i; u32 none[2] = { 0, 0 };
	if (pid) return pid;
	sys(NR_setsid);
	for (i = 0; i < 3; i++) sys(NR_close, i);
	fd = sys(NR_open, tty, 2, 0);		/* becomes the controlling tty */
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
	sys(NR_mkdir, "/data/etc", 0755); sys(NR_mkdir, "/data/root", 0700);
	if (sys(NR_mkdir, "/data/local", 0755) >= 0) sys(NR_mkdir, "/data/local/bin", 0755);
	if (sys(NR_lstat64, "/data/etc/os-release", &st) < 0) {
		while (nextname("/usr/share/etc", NULL, name, name) > 0) {
			u32 l = strlen(name) + 1; long n; memcpy(from + 15, name, l); memcpy(to + 10, name, l);
			if ((n = load(from, b, 512)) >= 0) { store(to, b, n); sys(NR_chmod, to, name[0] == 'r' ? 0755 : 0644); }	/* rc.local */
		}
		sys(NR_symlink, "/usr/share/os-release", "/data/etc/os-release");	/* this one belongs to the system, as elsewhere */
	}
	sys(NR_mount, "/data/etc", "/etc", NULL, 0x1000, 0); sys(NR_mount, "/data/root", "/root", NULL, 0x1000, 0);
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
	memcpy(b, "key ", 5);
	if (!spare("/etc/ssh_host_key") && pico("newkey", b, 65) >= 0) store("/etc/ssh_host_key", b, 64);
	memcpy(b, "key ", 5); if ((n = load("/etc/ssh_host_key", b + 4, 65)) == 64) pico(b, NULL, 0);
	memcpy(b, "pwhash ", 8); if ((n = load("/etc/ssh_password", b + 7, 97)) == 96) pico(b, NULL, 0);
	if ((n = sys(NR_open, "/etc/ssh_keys", 0, 0)) >= 0) {
		memcpy(b, "sshkey 0 ", 10);
		for (; sys(NR_read, n, b + 9, KEYREC) == KEYREC; b[7]++) b[73] = 0, pico(b, NULL, 0);
		sys(NR_close, n);
	}
	memcpy(b, "country ", 9); if (load("/etc/country", b + 8, 3) == 2) pico(b, NULL, 0);
	memcpy(b, "join\n", 6); if ((n = load("/etc/wifi", b + 5, 100)) > 0) pico(b, NULL, 0);
	if (spare("/etc/web")) pico("web 1", NULL, 0);
	memset(b, 0, sizeof b);
}
int init_main(int c, char **v)
{
	int pid, st, i, con = 0, spid[NSSH] = { 0 }; struct ts t; u32 set[2] = { 1 << (17 - 1) | 1 << (10 - 1), 0 };	/* SIGCHLD, SIGUSR1 */
	static char *shell[] = { "-sh", NULL }, *local[] = { "sh", "/etc/rc.local", NULL };
	(void)c; (void)v;
	if (sys(NR_getpid) != 1) return fail("init", 1);
	sys(NR_mount, "proc", "/proc", "proc", 0, 0);
	sys(NR_mount, "tmp", "/tmp", "ramfs", 0, 0);
	sys(NR_sigprocmask, 2, set, 0, 8);
	sys(NR_syslog, 8, 0, 3);	/* keep kernel chatter in dmesg */
	storage(); network();
	if (mbx->safe) ps("\nSafe mode: the board restarted three times after errors, so the network and rc.local are off.\ndmesg tells why; reboot tries again.\n");
	flush();
	if (!mbx->safe && spare("/etc/rc.local")) spawn("/dev/null", 0, local);
	for (;;) {
		while ((pid = sys(NR_wait4, -1, &st, 1, 0)) > 0) {
			if (pid == con) { con = 0; nap(200); }
			for (i = 0; i < NSSH; i++) if (pid == spid[i]) {
				spid[i] = 0; mbx->sess[i].status = st & 127 ? 128 + (st & 127) : st >> 8 & 255; mbx->sess[i].st = 3; RING_CORE1();
			}
		}
		if (mbx->attached && !con) con = spawn("/dev/hvc0", 0, shell);
		if (!mbx->attached && con) sys(NR_kill, -con, 1);
		for (i = 0; i < NSSH; i++) {
			struct sess *s = &mbx->sess[i];
			if (s->st == 1 && !s->hup) {
				char tty[] = "/dev/hvc1", *cmd[] = { "sh", "-c", s->cmd, NULL }; tty[8] += i;
				spid[i] = spawn(tty, !s->tty, s->cmd[0] ? cmd : shell);
				if (spid[i] > 0) s->pid = spid[i], s->st = 2; else spid[i] = 0, s->status = 126, s->st = 3;
				RING_CORE1();
			} else if (s->hup) {
				s->hup = 0;
				if (spid[i]) sys(NR_kill, -spid[i], 1), sys(NR_kill, -spid[i], 9); else if (s->st) s->st = 3, RING_CORE1();
			}
		}
		if (mbx->epoch) { t.s = mbx->epoch; t.ns = 0; mbx->epoch = 0; sys(NR_clock_settime, 0, &t); }
		sys(NR_sigtimedwait, set, 0, 0, 8);
	}
}
