#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
/* every process keeps its own numbers in all registers while others do the same */
int main(int c, char **v)
{
	float a[32], b[32]; int i, k, id = c > 1 ? atoi(v[1]) : 1, n = c > 2 ? atoi(v[2]) : 200, bad = 0;
	for (i = 0; i < 32; i++) a[i] = id * 1000 + i + .5f;
	__asm__ volatile("vldmia %0, {s0-s31}" : : "r"(a) : "s16", "s17", "s18", "s19", "s20", "s21", "s22", "s23", "s24", "s25", "s26", "s27", "s28", "s29", "s30", "s31");
	for (k = 0; k < n; k++) {
		__asm__ volatile("mov r0, #0x20000\n1: subs r0, #1\n bne 1b\n vstmia %0, {s0-s31}" : : "r"(b) : "r0", "memory");
		for (i = 0; i < 32; i++) if (*(int *)&a[i] != *(int *)&b[i]) bad++;
		if (k % 16 == 0) { usleep(1000); __asm__ volatile("vldmia %0, {s0-s31}" : : "r"(a)); }
	}
	printf("%d: %d wrong\n", id, bad); return bad != 0;
}
