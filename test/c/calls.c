/* Random calls into the kernel with bad and good arguments, as an ordinary user: calls SEED COUNT. The kernel has to survive. Used by test/calls.sh. */
#include <stdio.h>
#include <stdlib.h>
static unsigned x; static unsigned rnd(void) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
static char mem[3000]; static unsigned last[8];
static unsigned arg(void)
{
	static const unsigned odd[] = { 0, 1, 2, 3, 4, 8, 16, 100, 4095, 4096, 0x7fffffff, 0x80000000, 0xffffffff, 0xfffffff0, 0xfffff000, 0x20000000, 0x20000100, 0x20040000, 0x20080000, 0x20077ffc, 0x10000000, 0x10180000, 0x101ffff0, 0x10200000, 0x40000000, 0xd0000000, 0xe000ed00, 0x20082000 };
	switch (rnd() % 8) { case 0: case 1: return odd[rnd() % (sizeof odd / 4)]; case 2: case 3: return (unsigned)mem + rnd() % 2990; case 4: return rnd() % 12; case 5: return last[rnd() % 8]; case 6: return rnd() & 0xfff; } return rnd();
}
int main(int c, char **v)
{
	/* not: exit, fork, vfork, clone, exec, pause and what stops this program for good, reboot */
	static const unsigned short no[] = { 1, 2, 11, 29, 37, 67, 72, 88, 114, 120, 129, 136, 142, 168, 173, 174, 177, 179, 190, 238, 240, 248, 252, 256, 268, 280, 335, 336, 346, 435, 119, 387, 401, 413, 414, 416, 421, 422, 441, 449, 454, 455, 456, 0 };
	int i, n, k; x = atoi(v[1]) * 2654435761u | 1; n = atoi(v[2]);
	for (i = 0; i < n; i++) {
		register unsigned r7 __asm__("r7"), r0 __asm__("r0"), r1 __asm__("r1"), r2 __asm__("r2"), r3 __asm__("r3"), r4 __asm__("r4"), r5 __asm__("r5"); unsigned a[6], nr = rnd() % 467;
		if (rnd() % 3 == 0) { static const unsigned short good[] = { 3, 4, 5, 6, 10, 12, 19, 33, 38, 39, 41, 42, 45, 54, 55, 63, 78, 85, 90, 91, 122, 125, 140, 141, 145, 146, 163, 180, 181, 183, 191, 192, 195, 197, 217, 221, 263, 264, 322, 332, 359, 369, 392, 393 }; nr = good[rnd() % (sizeof good / 2)]; }
		for (k = 0; no[k] && no[k] != nr; k++) ; if (no[k]) continue;
		for (k = 0; k < 6; k++) a[k] = arg(); for (k = 0; k < 3; k++) *(unsigned *)(mem + rnd() % 740 * 4) = arg(); if (rnd() % 4 == 0) { static const char *const names[] = { "/tmp/f", "/dev/pico", "/dev/tty", "/proc/self/mem", "/proc/1/stat", "/dev/zero", "/tmp", "/proc/self/fd/1", "/dev/hvc0", "/proc/self/maps", "/", "/dev/random" }; a[nr >= 322 && nr < 335] = (unsigned)names[rnd() % 12]; }
		if ((nr == 6 || nr == 3 || nr == 54 || nr == 145 || nr == 180) && a[0] < 3) a[0] += 3; if (nr == 6 && a[0] < 3) continue; if (nr == 91 && a[0] - ((unsigned)mem & ~0xffff) < 0x20000) continue;
		if (c > 3) { printf("%u(%x, %x, %x, %x, %x, %x)\n", nr, a[0], a[1], a[2], a[3], a[4], a[5]); fflush(stdout); }
		r7 = nr; r0 = a[0]; r1 = a[1]; r2 = a[2]; r3 = a[3]; r4 = a[4]; r5 = a[5]; __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory"); if (r0 < 0xfffff000) last[i & 7] = r0;
	}
	puts("through"); return 0;
}
