/* scope: ADC captures of GP26-28 at up to 500000 samples a second. Programs may not use DMA
 * themselves, so core 1 fills a kernel buffer that /dev/pico hands over. Included by tools.c. */
#define SCOPE_N 2048u
/* Samples in a fresh page, moved so that they start at a rising edge; how many are left in *n. */
static u16 *capture(u32 ch, u32 *rate, u32 *n)
{
	char q[24] = "scope 0 ", *w = q + 8; u16 *b; u32 i, k, lo = 4095, hi = 0, mid, at = 0; long e; int fd;
	if (*rate < 750) *rate = 750;
	if (*rate > 500000) *rate = 500000;
	e = sys(NR_mmap2, 0, SCOPE_N * 2, 3, 0x22, -1, 0); if ((u32)e > 0xfffff000u) return NULL;
	b = (u16 *)e; R32(PADS_BANK0 + 4 + (26 + ch) * 4) = 0x80;
	q[6] += ch; for (k = 100000, i = *rate; k; k /= 10) *w++ = '0' + i / k % 10;
	fd = sys(NR_open, "/dev/pico", 2, 0); e = sys(NR_write, fd, q, w - q); if (e >= 0) e = sys(NR_read, fd, b, SCOPE_N * 2); sys(NR_close, fd);
	if (e != SCOPE_N * 2) return NULL;
	for (i = 0; i < SCOPE_N; i++) { b[i] &= 4095; if (b[i] < lo) lo = b[i]; if (b[i] > hi) hi = b[i]; }
	mid = (lo + hi) / 2;
	if (hi - lo > 60) for (i = 8; i < SCOPE_N / 2; i++) if (b[i] >= mid && b[i - 1] < mid && b[i - 8] < mid - (hi - lo) / 8) { at = i; break; }
	*n = SCOPE_N - at; return b + at;
}
static int scope_main(int c, char **v)
{
	u32 ch = c > 1 ? num(v[1], NULL) : 9, rate = c > 2 ? num(v[2], NULL) : 50000, n, i, x, y, lo, hi, w = 76, per, edges = 0, first = 0, last = 0, mn = 4095, mx = 0, mid; u16 *b;
	if (ch > 2 && ch >= 26 && ch <= 28) ch -= 26;
	if (ch > 2) { ps("usage: scope 0|1|2 [SAMPLES PER SECOND]   (GP26, GP27, GP28; 0 to 3.3 V only)\ntry it: pwm 15 1000 50, a wire from GP15 to GP26, scope 0\n"); return 1; }
	if (!(b = capture(ch, &rate, &n))) return fail("scope", 5);
	n = SCOPE_N / 2; per = n / w;
	for (i = 0; i < n; i++) { if (b[i] < mn) mn = b[i]; if (b[i] > mx) mx = b[i]; }
	mid = (mn + mx) / 2;
	for (y = 16; y--; ) {
		pf(y % 5 == 0 ? "%u.%u|" : "   |", y * 33 / 15 / 10, y * 33 / 15 % 10);
		for (x = 0; x < w; x++) {
			for (lo = 4095, hi = 0, i = x * per; i <= (x + 1) * per; i++) { if (b[i] < lo) lo = b[i]; if (b[i] > hi) hi = b[i]; }
			lo = lo * 32 / 4096; hi = hi * 32 / 4096;	/* half rows */
			i = (lo <= y * 2 && hi >= y * 2 ? 1 : 0) | (lo <= y * 2 + 1 && hi >= y * 2 + 1 ? 2 : 0);
			ps(i == 3 ? "\342\226\210" : i == 2 ? "\342\226\200" : i ? "\342\226\204" : " ");
		}
		pc('\n');
	}
	if (mx - mn > 60) for (i = 4; i < n; i++) if (b[i] >= mid && b[i - 1] < mid && b[i - 4] < mid) { if (!edges++) first = i; last = i; }
	pf("%u us across, %u to %u mV", (u32)((u64)w * per * 1000000 / rate), mn * 3300 / 4096, mx * 3300 / 4096);
	if (edges > 1) pf(", about %u Hz", (u32)((u64)rate * (edges - 1) / (last - first)));
	pc('\n'); return 0;
}
