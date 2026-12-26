/* cc -r life.c      Conway's game of life; Ctrl-C ends it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#define W 64
#define H 22
static unsigned char a[H][W], b[H][W];
int main(int argc, char **argv)
{
	int x, y, n = argc > 1 ? atoi(argv[1]) : 100000;
	srand(time(NULL)); for (y = 0; y < H; y++) for (x = 0; x < W; x++) a[y][x] = rand() % 4 == 0;
	printf("\033[2J");
	while (n--) {
		printf("\033[H");
		for (y = 0; y < H; y++) { for (x = 0; x < W; x++) putchar(a[y][x] ? 'o' : ' '); putchar('\n'); }
		for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
			int i, j, k = -a[y][x]; for (i = -1; i < 2; i++) for (j = -1; j < 2; j++) k += a[(y + i + H) % H][(x + j + W) % W];
			b[y][x] = k == 3 || (k == 2 && a[y][x]);
		}
		memcpy(a, b, sizeof a); fflush(stdout); usleep(100000);
	}
	return 0;
}
