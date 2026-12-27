/* selftest: checks the board after flashing. Everything it touches is put back. */
static int bad_;
static void verdict(const char *what, int ok) { pf("%s  %-14s ", ok ? "ok  " : "FAIL", what); if (!ok) bad_++; }
static u32 ram_block(u32 *p, u32 n)	/* returns the number of wrong words */
{
	u32 i, k, e = 0;
	for (k = 0; k < 3; k++) {	/* address, inverse, checkerboard */
		for (i = 0; i < n; i++) p[i] = k == 0 ? (u32)(p + i) : k == 1 ? ~(u32)(p + i) : i & 1 ? 0xaaaaaaaa : 0x55555555;
		asm volatile("" : : : "memory");
		for (i = 0; i < n; i++) e += p[i] != (k == 0 ? (u32)(p + i) : k == 1 ? ~(u32)(p + i) : i & 1 ? 0xaaaaaaaa : 0x55555555);
	}
	return e;
}
int selftest_main(int c, char **v)
{
	const u32 *seal = (const u32 *)0x1007fff0; const u8 *f = (const u8 *)0x10000000; char *const r = scratch;
	void *blk[16]; u32 len[16], n = 0, sz, i, k, e = 0, crc = ~0u, tab[16]; struct ts t = { 0, 50000000 }; int m, fd; long x;
	(void)c; (void)v; bad_ = 0;
	i = R32(0x40000000); verdict("chip", (i >> 12 & 0xffff) == 4); pf("RP2350, revision %u\n", i >> 28); flush();
	/* the image against the checksum that tools/mkimage.py stored next to the device tree */
	for (i = 0; i < 16; i++) { for (k = i, m = 0; m < 4; m++) k = k >> 1 ^ (k & 1 ? 0xedb88320 : 0); tab[i] = k; }
	sz = seal[0] == 0x4f434950 ? seal[1] : 0;
	for (i = 0; i < sz && i < 0x200000; i++) { crc ^= (i & ~15u) == 0x7fff0 ? 0xff : f[i]; crc = crc >> 4 ^ tab[crc & 15]; crc = crc >> 4 ^ tab[crc & 15]; }
	verdict("system image", sz && ~crc == seal[2]); pf("%u bytes, checksum %08x\n", sz, ~crc); flush();
	for (sz = 131072; sz >= 4096 && n < 16; ) { x = sys(NR_mmap2, 0, sz, 3, 0x22, -1, 0); if ((u32)x > 0xfffff000u) sz /= 2; else blk[n] = (void *)x, len[n++] = sz; }
	for (i = k = 0; i < n; i++) k += len[i], e += ram_block(blk[i], len[i] / 4);
	while (n--) sys(91, blk[n], len[n]);
	verdict("memory", k && !e); pf("%u KB of free RAM, %u wrong words\n", k / 1024, e); flush();
	{ char *spy[] = { "crash", "kernel", NULL }; m = run(spy); fd = sys(NR_open, "/etc/passwd", 0, 0); x = sys(NR_read, fd, 0x20000100, 1); sys(NR_close, fd);
	verdict("protection", m == 139 && x < 0); ps(m == 139 && x < 0 ? "programs cannot reach the kernel\n" : "a program can read the kernel's memory\n"); flush(); }
	i = R32(0x400b0028); sys(NR_nanosleep, 1, 0, &t, 0); i = R32(0x400b0028) - i;
	verdict("clock", i >= 50000 && i < 70000); pf("a 50 ms pause took %u.%u ms\n", i / 1000, i / 100 % 10);
	m = centi(); verdict("temperature", m > -2000 && m < 8500); pf("%d.%d C\n", m / 100, m / 10 % 10); flush();
	for (i = 0; i < 1024; i++) buf[i] = i * 7 ^ i >> 3;
	fd = sys(NR_open, "/data/.selftest", 01101, 0600); x = sys(NR_write, fd, buf, 1024); sys(NR_close, fd); memset(buf, 0, 1024);
	fd = sys(NR_open, "/data/.selftest", 0, 0); x += sys(NR_read, fd, buf, 1024); sys(NR_close, fd); sys(NR_unlink, "/data/.selftest");
	for (i = e = 0; i < 1024; i++) e += (u8)buf[i] != (u8)(i * 7 ^ i >> 3);
	verdict("/data", x == 2048 && !e); ps("written, read back, removed\n"); flush();
	x = pico("led 1", NULL, 0); verdict("radio", x >= 0); pf(x < 0 ? "the Wi-Fi chip did not start (%d)\n" : "firmware loaded, the LED is on\n", (int)x); flush();
	if (x >= 0) {
		x = pico("scan", NULL, 0);
		for (i = 0; x >= 0 && i < 24; i++) { t.ns = 250000000; sys(NR_nanosleep, 1, 0, &t, 0); if ((x = pico("scanned", r, 768)) < 0 || r[0] == 'd') break; }
		for (i = n = 0; x >= 0 && r[i]; i++) n += r[i] == '\n';
		verdict("antenna", x >= 0 && n > 1); pf("%u networks in range\n", n ? n - 1 : 0); pico("led 0", NULL, 0);
	}
	if (bad_) pf("%d checks failed\n", bad_); else ps("everything works\n");
	return !!bad_;
}
