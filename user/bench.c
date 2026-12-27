/* bench: how fast this board is, in numbers that can be compared: one line each, NAME VALUE UNIT, for a table or a script */
#define US R32(0x400b0028)
static void line_(const char *what, u32 n, u32 us, const char *unit)	/* n things in us microseconds, each: nanoseconds or KB/s */
{
	u32 v = unit[0] == 'K' ? (u32)((u64)n * 1000000 / 1024 / (us ? us : 1)) : unit[0] == 'n' ? (u32)((u64)us * 1000 / n) : us / n; pf("%-34s %9u %s\n", what, v, unit); flush();
}
static u32 __attribute__((noinline, aligned(16))) spin(u32 n) { u32 a = 1; do a = a * 5 + 1; while (--n); return a; }	/* 16 bytes of code */
int bench_main(int c, char **v)
{
	u32 *m, i, n, t, x = 0; u32 (*volatile f)(u32) = spin; static char *nothing[] = { "true", NULL }; struct ts z = { 0, 0 }; int fd, p[2], pid; char *b; (void)c; (void)v;
	if (BADPTR(m = (u32 *)sys(NR_mmap2, 0, 32768, 7, 0x22, -1, 0))) return bad("not enough memory");
	b = (char *)m; pf("PicoLinux " VERSION ", chip revision %u, %d C\n", R32(0x40000000) >> 28, centi() / 100);
	f(100); t = US; x += f(1000000); line_("a round of a loop, code in flash", 1000000, US - t, "ns");
	memcpy(m, (void *)((u32)spin & ~1u), 64); __asm__ volatile("dsb\n isb"); f = (u32 (*)(u32))((u32)m | 1); t = US; x += f(1000000); line_("the same, code in RAM", 1000000, US - t, "ns");
	t = US; for (n = 0; n < 16; n++) memcpy(b + 16384, b, 16384); line_("copying RAM", 16 * 16384, US - t, "KB/s");
	{ const volatile u32 *q = (const volatile u32 *)0x10080000; t = US; for (i = 0; i < 131072; i += 2) x += q[i]; line_("reading flash, 512 KB in a row", 524288, US - t, "KB/s");	/* every line of the cache once */
	  t = US; for (n = 0; n < 32; n++) for (i = 0; i < 1024; i += 2) x += q[i]; line_("reading flash, from its cache", 32 * 4096, US - t, "KB/s"); }
	t = US; for (i = 0; i < 2000; i++) sys(NR_getpid); line_("a call into the kernel", 2000, US - t, "ns");
	for (n = t = 0; n < 50; n++) { b = (char *)sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0); i = US; *(volatile char *)b = 1; t += US - i; sys(91, b, 4096); } line_("the first touch of new memory", 50, t, "ns");
	if (!sys(359, p, 0)) { char k; if (!(pid = vfork())) { char *w[] = { "cat", NULL }; char path[120]; sys(63, p[0], 0); sys(NR_close, p[1]); sys(63, sys(NR_open, "/dev/null", 1, 0), 1); sys(NR_execve, whereis("cat", path), w, environ); sys(NR_exit, 127); }
		sys(NR_close, p[0]); (void)k; b = (char *)m; t = US; for (n = 0; n < 64; n++) sys(NR_write, p[1], b, 4096); sys(NR_close, p[1]); sys(NR_wait4, pid, 0, 0, 0); line_("a pipe between two programs", 64 * 4096, US - t, "KB/s"); }
	t = US; for (i = 0; i < 20; i++) run(nothing); line_("starting a command", 20, US - t, "us");
	z.ns = 1000000; for (i = t = 0; i < 20; i++) { n = US; sys(NR_nanosleep, 1, 0, &z, 0); t += US - n; } line_("a pause of 1000 us", 20, t, "us");
	fd = sys(NR_open, "/data/.bench", 01101, 0600); for (i = 0; i < 8192; i++) m[i] = i * 2654435761u;	/* nothing that jffs2 could make smaller */
	t = US; for (i = 0; i < 4; i++) sys(NR_write, fd, m, 32768); sys(NR_close, fd); line_("writing a file, 128 KB", 131072, US - t, "KB/s");
	fd = sys(NR_open, "/data/.bench", 0, 0); t = US; while ((long)(n = sys(NR_read, fd, m, 32768)) > 0) ; sys(NR_close, fd); line_("reading it", 131072, US - t, "KB/s"); sys(NR_unlink, "/data/.bench");
	return !x;
}
