/* service, crontab, logger, last: what runs without anybody at a terminal. init does the work (see init.c). */
#include "pico.h"
#include "../kernel/shm.h"
#define mbx ((struct shm *)SHM_ADDR)
#define CRONTAB "/etc/crontabs/root"
static u32 now(void) { struct ts t; sys(NR_clock_gettime, 1, &t); return t.s; }
static char *script(char *b, const char *n) { memcpy(b, "/etc/init.d/", 12); memcpy(b + 12, n, strlen(n) + 1); return b; }
static struct svc *slot(const char *n) { struct svc *s; for (s = mbx->svc; s < mbx->svc + NSVC; s++) if (!strcmp(s->name, n)) return s; return NULL; }
static int state(const char *n)	/* one line; 0 when it runs */
{
	char p[40]; struct stat64 st; struct svc *s = slot(n); int on = sys(NR_stat64, script(p, n), &st) >= 0 && st.mode & 0111; u32 t = s ? now() - s->since : 0;
	pf("%-19s %-9s", n, on ? "enabled" : "disabled");
	if (!s) ps("not started\n");
	else if (s->pid) pf("running, number %d, for %u:%02u:%02u\n", s->pid, t / 3600, t / 60 % 60, t % 60);
	else if (s->want) pf("failed (%s %d), starts again soon\n", s->sig ? "signal" : "code", s->sig ? s->sig : s->code);
	else pf(s->sig || s->code ? "stopped\n" : "done\n");
	return !(s && s->pid);
}
int service_main(int c, char **v)	/* service NAME VERB, or systemctl VERB NAME */
{
	const char *n = c > 1 ? v[1] : NULL, *k = c > 2 ? v[2] : NULL; char p[40], name[NAMELEN] = ""; struct svc *s; struct stat64 st; int i; long r;
	if (pico("mailbox", p, sizeof p) < 0) return bad("only root can do this");
	if (me[0] == 's' && me[1] == 'y') { const char *t = n; n = k; k = t; }
	if (!n || (me[1] == 'e' && v[1][0] == '-')) { i = 0; while (nextname("/etc/init.d", NULL, name, name) > 0) if (strlen(name) < sizeof s->name) state(name), i++; if (!i) ps("no services: a script in /etc/init.d is one, see man service\n"); return 0; }
	if (!k) return c == 2 && me[1] == 'e' ? state(n) : usage();
	if (strlen(n) > sizeof s->name - 1 || strchr(n, '/') || (sys(NR_stat64, script(p, n), &st) < 0 && !(slot(n) && !strcmp(k, "stop")))) return fail(n, 2);
	if (!strcmp(k, "status")) return state(n) ? 3 : 0;
	if (!strcmp(k, "enable") || !strcmp(k, "disable")) { r = sys(NR_chmod, p, k[0] == 'e' ? 0755 : 0644); return r < 0 ? fail(p, r) : 0; }
	s = slot(n);
	if (!strcmp(k, "start") || !strcmp(k, "restart")) {
		if (!s) { for (s = mbx->svc; s < mbx->svc + NSVC && s->name[0] && (s->pid || s->want); s++) ; if (s == mbx->svc + NSVC) return bad("8 services are the most"); memset(s->name, 0, sizeof s->name); s->pid = 0; }
		s->fails = s->sig = s->code = 0; memcpy(s->name, n, strlen(n) + 1); s->want = 1;
		if (k[0] == 'r' && s->pid) sys(NR_kill, -s->pid, 15);
	} else if (!strcmp(k, "stop")) { if (s && s->want) s->since = now(), s->want = 0; }
	else return usage();
	sys(NR_kill, 1, 1);
	for (i = 0; i < 70; i++) { nap(i < 5 ? 40 : 100); if (k[2] == 'o' ? !s || !s->pid : s->pid || !s->want || s->fails) break; }	/* st-o-p */
	return k[2] == 'o' ? s && s->pid : (nap(200), !s->pid && s->want) ? state(n), 1 : 0;
}
int crontab_main(int c, char **v)
{
	const char *a[1] = { NULL }; u32 f = opts(&c, &v, "elru:", a); long r; int fd = 0, out; struct stat64 st;
	if (f & 2 || (!f && !c && term(0, NULL))) { if ((fd = sys(NR_open, CRONTAB, 0, 0)) < 0) return bad("no crontab for root: crontab -e makes one"); while ((r = sys(NR_read, fd, scratch, 512)) > 0) sys(NR_write, 1, scratch, r); return 0; }
	if (f & 4) { r = sys(NR_unlink, CRONTAB); return r < 0 && r != -2 ? fail(CRONTAB, r) : 0; }
	sys(NR_mkdir, "/etc/crontabs", 0755);
	if (f & 1) {
		static const char empty[] = "# minute (0-59)  hour (0-23)  day (1-31)  month (1-12)  weekday (0-6, 0 is Sunday)  command\n# For example: */5 8-17 * * mon-fri  temp >> /root/temperatures\n# What a command prints goes to dmesg. Also: @reboot @hourly @daily @weekly @monthly\n";
		const char *e = env("EDITOR"), *w[3]; if (sys(NR_stat64, CRONTAB, &st) < 0) store(CRONTAB, empty, sizeof empty - 1);
		w[0] = e ? e : "nano"; w[1] = CRONTAB; w[2] = NULL; r = run((char **)w); sys(NR_kill, 1, 1); return r;
	}
	if (c && strcmp(v[0], "-") && (fd = sys(NR_open, v[0], 0, 0)) < 0) return fail(v[0], fd);
	if ((out = sys(NR_open, CRONTAB ".new", 01101, 0600)) < 0) return fail(CRONTAB, out);
	while ((r = sys(NR_read, fd, scratch, 512)) > 0) if ((r = sys(NR_write, out, scratch, r)) < 0) break;
	sys(NR_close, out); if (r < 0) { sys(NR_unlink, CRONTAB ".new"); return fail(CRONTAB, r); }
	sys(NR_rename, CRONTAB ".new", CRONTAB); sys(NR_kill, 1, 1); return 0;
}
int logger_main(int c, char **v)	/* a line for dmesg, or one for each line of the input */
{
	const char *a[2] = { "root", NULL }; u32 n = 0, k, i, l; long r; int fd; opts(&c, &v, "t:p:s", a);
	if ((fd = sys(NR_open, "/dev/kmsg", 1, 0)) < 0) return fail("/dev/kmsg", fd);
	k = strlen(a[0]); if (k > 40) k = 40; memcpy(scratch, a[0], k); scratch[k++] = ':'; scratch[k++] = ' ';
	if (c) { for (n = k, i = 0; i < (u32)c && n + (l = strlen(v[i])) < 900; i++) memcpy(scratch + n, v[i], l), n += l, scratch[n++] = ' '; if (n > k) n--; scratch[n++] = '\n'; r = sys(NR_write, fd, scratch, n);	/* the new line ends the record */ return r < 0 ? fail("logger", r) : 0; }
	for (n = k; ; ) { r = sys(NR_read, 0, scratch + n, 1); if (r == 1 && scratch[n] != '\n' && n < 900) { n++; continue; } if (n > k) scratch[n] = '\n', sys(NR_write, fd, scratch, n + 1); n = k; if (r != 1) return 0; }
}
/* ---- last, lastb: who has logged in, and who has tried ---- */
static void address(u32 ip) { char b[20], *p = b; int i; for (i = 0; i < 4; i++, ip >>= 8) { u32 x = ip & 255; if (i) *p++ = '.'; if (x > 99) *p++ = '0' + x / 100; if (x > 9) *p++ = '0' + x / 10 % 10; *p++ = '0' + x % 10; } *p = 0; pf("%-16s", b); }
int last_main(int c, char **v)
{
	struct ts t; struct when w; char rule[80]; const char *z = tzrule(rule); u32 up, i, k, n; (void)c; (void)v;
	if (pico("mailbox", scratch, 8) < 0) return bad("only root can do this");
	do n = R32(0x400b0024), up = ((u64)n << 32 | R32(0x400b0028)) / 1000000; while (n != R32(0x400b0024));	/* the clock of core 1 */
	sys(NR_clock_gettime, 0, &t); t.s -= up;
	if (me[4]) for (i = 0; i < NVISIT; i++) {	/* lastb: the newest first */
		struct miss *m, *best = NULL; for (m = mbx->miss, k = 0; k < NVISIT; k++, m++) if (m->n && !(scratch[k + 8] == 'x') && (!best || m->when > best->when)) best = m;
		if (!best) break; scratch[best - mbx->miss + 8] = 'x'; pf("%-5s", best->how == 'w' ? "web" : "ssh"); address(best->ip); when((u32)t.s + best->when, z, &w); stamp("%a %b %e %H:%M", (u32)t.s + best->when, &w); pf("  %u wrong\n", best->n);
	}
	else for (n = mbx->visits, i = 1; i <= NVISIT && i <= n; i++) {
		struct visit *s = &mbx->visit[(n - i) % NVISIT]; u32 in = (u32)t.s + s->in, out = (u32)t.s + s->out, d = (s->out - s->in) / 60;
		pf("%-5s", s->how == 'w' ? "web" : "ssh"); address(s->ip); if (s->how > '0' && s->how < '5') pf("key %c     ", s->how); else ps("password  ");
		when(in, z, &w); stamp("%a %b %e %H:%M", in, &w); if (s->how == 'w') { pc('\n'); continue; } if (!s->out) { ps("   still here\n"); continue; } when(out, z, &w); stamp(" - %H:%M", out, &w); pf("  (%02u:%02u)\n", d / 60, d % 60);
	}
	pf("\nsince the start of the board, at most the last %u\n", NVISIT); return 0;
}
