/* cc mandel.c -o mandel && ./mandel      The Mandelbrot set in letters. */
#include <stdio.h>
int main(void)
{
	int x, y, i;
	for (y = -12; y <= 12; y++) {
		for (x = -52; x < 26; x++) {
			int a = 0, b = 0, cr = x * 164, ci = y * 410;	/* 4096 is 1 */
			for (i = 0; i < 60; i++) {
				int aa = a * a >> 12, bb = b * b >> 12;
				if (aa + bb > 4 << 12) break;
				b = (a * b >> 11) + ci; a = aa - bb + cr;
			}
			putchar(i == 60 ? '@' : " .:-=+*#%"[i % 9]);
		}
		putchar('\n');
	}
	return 0;
}
