/* snake: grows with every berry. Arrows or w a s d steer, p waits, q leaves. The best result is in /data/snake. */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pico.h>

#define W 34 /* a place is two columns wide, so that it is about square */
#define H 18
static unsigned char field[H][W]; /* 0 nothing, 1 to 4 a piece of the snake and where the next one lies, 9 a berry */
static const int dx[] = { 0, 1, 0, -1, 0 }, dy[] = { 0, 0, 1, 0, -1 }; /* right, down, left, up */
static int hx, hy, tx, ty, dir, next, length, best;

static void at(int x, int y, const char *s) { printf("\033[%d;%dH%s", y + 2, 2 * x + 2, s); }

static void berry(void) {
	int x, y;
	do {
		x = rand() % W;
		y = rand() % H;
	} while (field[y][x]);
	field[y][x] = 9;
	at(x, y, "\033[38;5;204m\xe2\x97\x8f\033[0m ");
}

static void status(void) {
	printf("\033[%d;2H\033[1m%d\033[0m berries   best %d   \033[38;5;245marrows steer, p waits, q leaves\033[0m\033[K",
	       H + 3, length - 3, best);
}

static void begin(void) {
	int i;
	printf("\033[2J\033[H\033[38;5;245m");
	for (i = 0; i < H + 2; i++) {
		int k;
		printf("\033[%d;1H", i + 1);
		if (i == 0 || i == H + 1) {
			fputs(i ? "\xe2\x94\x94" : "\xe2\x94\x8c", stdout);
			for (k = 0; k < 2 * W; k++)
				fputs("\xe2\x94\x80", stdout);
			fputs(i ? "\xe2\x94\x98" : "\xe2\x94\x90", stdout);
		} else
			printf("\xe2\x94\x82\033[%dC\xe2\x94\x82", 2 * W);
	}
	printf("\033[0m");
	memset(field, 0, sizeof field);
	length = 3;
	dir = next = 1;
	tx = W / 2 - 3;
	hx = tx + 2;
	ty = hy = H / 2;
	for (i = 0; i < 3; i++) {
		field[hy][tx + i] = 1;
		at(tx + i, hy, "\033[48;5;78m  \033[0m");
	}
	berry();
	status();
}

static int steer(int ms) /* takes keys for so long; 0: leave */
{
	unsigned until = millis() + ms;
	int left;
	while ((left = until - millis()) > 0) {
		struct pollfd p = { 0, POLLIN, 0 };
		char c, e[2];
		int to = 0;
		fflush(stdout);
		if (poll(&p, 1, left) <= 0)
			break;
		if (read(0, &c, 1) != 1 || c == 'q' || c == 3)
			return 0;
		if (c == 27 && read(0, e, 1) == 1 && read(0, e + 1, 1) == 1)
			to = e[1] == 'C' ? 1 : e[1] == 'B' ? 2 : e[1] == 'D' ? 3 : e[1] == 'A' ? 4 : 0;
		if (c == 'd' || c == 's' || c == 'a' || c == 'w')
			to = c == 'd' ? 1 : c == 's' ? 2 : c == 'a' ? 3 : 4;
		if (c == 'p') {
			if (read(0, &c, 1) != 1 || c == 'q')
				return 0;
			until = millis() + ms;
		}
		if (to && (to ^ dir) & 1) /* not back into itself */
			next = to;
	}
	return 1;
}

static int move(void) /* 0: it has hit something */
{
	int x, y, was;
	dir = next;
	x = hx + dx[dir];
	y = hy + dy[dir];
	if (x < 0 || x >= W || y < 0 || y >= H)
		return 0;
	was = field[y][x];
	if (was && was != 9 && !(x == tx && y == ty))
		return 0;
	if (was != 9) { /* the tail follows */
		int d = field[ty][tx];
		field[ty][tx] = 0;
		at(tx, ty, "  ");
		tx += dx[d];
		ty += dy[d];
	}
	field[hy][hx] = dir;
	at(hx, hy, "\033[48;5;78m  \033[0m");
	hx = x;
	hy = y;
	field[y][x] = dir;
	at(x, y, "\033[48;5;120m  \033[0m");
	if (was == 9) {
		length++;
		if (length - 3 > best)
			best = length - 3;
		if (length < W * H)
			berry();
		status();
	}
	return 1;
}

int main(void) {
	FILE *f = fopen("/data/snake", "r");
	int was, go = 1;
	char c;
	if (f) {
		if (fscanf(f, "%d", &best) != 1)
			best = 0;
		fclose(f);
	}
	was = best;
	srand(micros());
	system("stty raw -echo");
	printf("\033[?1049h\033[?25l");
	while (go) {
		begin();
		while ((go = steer(length > 60 ? 70 : 160 - length * 3 / 2)) && move())
			;
		if (!go)
			break;
		printf("\033[%d;%dH\033[48;5;125m\033[1m  %d berries. Enter: again, q: enough  \033[0m", H / 2 + 1, W - 16,
		       length - 3);
		fflush(stdout);
		do
			go = read(0, &c, 1) == 1 && c != 'q' && c != 3;
		while (go && c != '\r' && c != '\n');
	}
	printf("\033[?25h\033[?1049l");
	fflush(stdout);
	system("stty sane");
	if (best > was && (f = fopen("/data/snake", "w"))) {
		fprintf(f, "%d\n", best);
		fclose(f);
	}
	return 0;
}
