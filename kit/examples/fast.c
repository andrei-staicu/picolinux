/* picobuild fast.c -O2      the same C as for cc on the board, but optimized: 64-bit numbers and real doubles too */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdint.h>
#include <pico.h>
static int down(const void *a, const void *b) { return *(const int *)b - *(const int *)a; }
int main(int argc, char **argv)
{
	uint64_t f = 1; int i, v[] = { 3, 9, 1, 7 }, n = 0, a; char w[10]; double x = 2; unsigned t = micros();
	for (i = 2; i <= 20; i++) f *= i;
	for (i = 0; i < 20; i++) x = (x + 2 / x) / 2;
	qsort(v, 4, sizeof *v, down); a = sscanf("12 abc", "%d %9s", &n, w);
	printf("20! = %llu, square root of 2 = %.15f, sin(1) = %f, %s\n", (unsigned long long)f, x, sin(1), argc > 1 ? argv[1] : "-");
	printf("%d %d %d %d, %d %d %s, %d us\n", v[0], v[1], v[2], v[3], a, n, w, micros() - t < 100000); fprintf(stderr, "done %.1f\n", 1.5); return 3;
}
