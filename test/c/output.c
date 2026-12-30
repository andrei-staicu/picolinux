/* How long a line of output takes, and a short job right after it: depends on where the kernel lies in flash (kernel/rp2350.c). */
#include <stdio.h>
#include <stdlib.h>
#include <pico.h>
static volatile int m[256];
int main(void) { unsigned t0, t1, t2, a[3][100]; int i, j, k, n, s = 0;
 for (i = 0; i < 100; i++) { t0 = micros(); printf("x %d\n", i); fflush(stdout); t1 = micros(); for (k = 0; k < 256; k++) s += m[k]; t2 = micros(); a[0][i] = t1 - t0; a[1][i] = t2 - t1; a[2][i] = t2 - t0; }
 for (k = 0; k < 3; k++) { for (i = 0; i < 100; i++) for (j = i + 1; j < 100; j++) if (a[k][j] < a[k][i]) n = a[k][i], a[k][i] = a[k][j], a[k][j] = n; printf("R %s med %u\n", k == 0 ? "output" : k == 1 ? "job" : "both", a[k][50]); }
 return s; }
