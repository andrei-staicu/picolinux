/* Memory that a program has given back must be out of its reach at once, and what it kept must stay whole: remap MODE.
 * keep: exit 0; the others touch what is gone and have to be stopped (139). Run by test/protect.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
long syscall(long nr, long a, long b, long c, long d, long e, long f);
#define P 4096
static char *map(int pages) { return (char *)syscall(192, 0, pages * P, 3, 0x22, -1, 0); }
static void unmap(char *p, int pages) { syscall(91, (long)p, pages * P, 0, 0, 0, 0); }
#define BAD(p) ((unsigned)(p) > 0xfffff000u)
int main(int c, char **v)
{
	char *p[24], *q; int i, k, n; unsigned seed = 7; volatile char *z; char m = c > 1 ? v[1][0] : 'k';
	if (m == 'k') {					/* keep: more places than the kernel has regions or remembers, some always coming and going */
		int len[16] = { 0 };			/* 64 KB at most: three of them run at once */
		for (k = 0; k < 6000; k++) {
			seed = seed * 1103515245 + 12345; i = (seed >> 16) % 16;
			if (!len[i]) { n = 1; if (BAD(p[i] = map(n))) continue; len[i] = n; for (n *= P; n; n -= 512) p[i][n - 1] = i, p[i][n - 512] = i; }
			else { for (n = len[i] * P; n; n -= 512) if (p[i][n - 1] != i || p[i][n - 512] != i) return printf("wrong at %p\n", p[i]), 1; if (seed >> 28 < 6) unmap(p[i], len[i]), len[i] = 0; }
		}
		return 0;
	}
	if (BAD(q = map(4))) return 2;
	memset(q, 1, 4 * P); z = q;
	if (m == 'w') unmap(q, 4);			/* whole */
	if (m == 'f') unmap(q, 1);			/* the first page of four */
	if (m == 'l') unmap(q + 3 * P, 1), z = q + 3 * P;
	if (m == 's') syscall(163, (long)q, 4 * P, P, 0, 0, 0), z = q + 2 * P;	/* made shorter */
	if (m == 'n') {					/* a neighbour stays */
		for (i = 0; i < 24; i++) if (!BAD(p[i] = map(1))) p[i][0] = 1;
		for (i = 0; i < 24; i += 2) if (!BAD(p[i])) unmap(p[i], 1);
		for (i = 1; i < 24; i += 2) if (!BAD(p[i]) && p[i][0] != 1) return 3;
		z = p[4];
	}
	if (m == 't') { unmap(q, 4); sleep(1); }	/* other programs ran in between */
	if (c > 2) *z = 2; else i = *z;
	return 0;
}
