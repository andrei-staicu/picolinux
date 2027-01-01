/* chip8: plays programs for CHIP-8, the little machine of 1977 that exists in software only.
 *   chip8                  shows the games that came along      chip8 NAME    plays one of them
 *   chip8 [-s STEPS] [-o] FILE.ch8      STEPS of the machine for each picture (15); -o: with the habits of the first one, of 1977
 *   chip8 -t PICTURES [-k KEYS] .. FILE plays by itself, prints the last picture. KEYS: 3:5 presses key 5 in the third picture, 9:. lets go
 * Its sixteen keys are 1234 qwer asdf zxcv; the arrows are 5 8 7 9 (w s a d), the space bar is 6 (e). Esc leaves, Enter begins again. */
#include <poll.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pico.h>

#define GAMES "/usr/local/share/chip8/"
typedef unsigned int u32;
typedef unsigned char u8;
static u8 m[4096], v[16], delay_, sound_; static unsigned short pc, I, stack[16], sp; static u32 scr[32][2], shown[32][2]; static int down = -1, before = -1, old, waits, asked = -1; static const char *broken;
static const u8 font[80] = { 0xf0, 0x90, 0x90, 0x90, 0xf0, 0x20, 0x60, 0x20, 0x20, 0x70, 0xf0, 0x10, 0xf0, 0x80, 0xf0, 0xf0, 0x10, 0xf0, 0x10, 0xf0, 0x90, 0x90, 0xf0, 0x10, 0x10, 0xf0, 0x80, 0xf0, 0x10, 0xf0, 0xf0, 0x80, 0xf0, 0x90, 0xf0, 0xf0, 0x10, 0x20, 0x40, 0x40,
	0xf0, 0x90, 0xf0, 0x90, 0xf0, 0xf0, 0x90, 0xf0, 0x10, 0xf0, 0xf0, 0x90, 0xf0, 0x90, 0x90, 0xe0, 0x90, 0xe0, 0x90, 0xe0, 0xf0, 0x80, 0x80, 0x80, 0xf0, 0xe0, 0x90, 0x90, 0x90, 0xe0, 0xf0, 0x80, 0xf0, 0x80, 0xf0, 0xf0, 0x80, 0xf0, 0x80, 0x80 };

static int sprite(int x, int y, int n)
{
	int i, hit = 0; x &= 63; y &= 31;
	for (i = 0; i < n; i++, y++) {
		u32 w = (u32)m[(I + i) & 4095] << 24, a, b; if (y > 31) { if (old) break; y = 0; }
		a = x < 32 ? w >> x : 0; b = x < 32 ? x > 24 ? w << (32 - x) : 0 : w >> (x - 32); if (x > 56 && !old) a |= w << (64 - x);
		hit |= (scr[y][0] & a) || (scr[y][1] & b); scr[y][0] ^= a; scr[y][1] ^= b;
	}
	return hit;
}
static void steps(int n)	/* one picture */
{
	while (n-- > 0 && !broken) {
		u32 op = m[pc & 4095] << 8 | m[(pc + 1) & 4095], x = op >> 8 & 15, y = op >> 4 & 15, k = op & 255, a = op & 4095, t; pc += 2;
		switch (op >> 12) {
		case 0: if (op == 0xe0) memset(scr, 0, sizeof scr); else if (op == 0xee) { if (!sp) { broken = "it returns to nowhere"; break; } pc = stack[--sp]; } else broken = "this is no program for CHIP-8"; break;
		case 1: if (a == pc - 2) { pc = a; return; } pc = a; break;	/* the end of many programs: a circle */
		case 2: if (sp > 15) { broken = "it calls too deep"; break; } stack[sp++] = pc; pc = a; break;
		case 3: if (v[x] == k) pc += 2; break; case 4: if (v[x] != k) pc += 2; break; case 5: if (v[x] == v[y]) pc += 2; break; case 6: v[x] = k; break; case 7: v[x] += k; break;
		case 8: switch (op & 15) { case 0: v[x] = v[y]; break; case 1: v[x] |= v[y]; if (old) v[15] = 0; break; case 2: v[x] &= v[y]; if (old) v[15] = 0; break; case 3: v[x] ^= v[y]; if (old) v[15] = 0; break; case 4: t = v[x] + v[y]; v[x] = t; v[15] = t > 255; break; case 5: t = v[x] >= v[y]; v[x] -= v[y]; v[15] = t; break; case 6: t = v[y] & 1; v[x] = v[y] >> 1; v[15] = t; break; case 7: t = v[y] >= v[x]; v[x] = v[y] - v[x]; v[15] = t; break; case 14: t = v[y] >> 7; v[x] = v[y] << 1; v[15] = t; break; default: broken = "this is no program for CHIP-8"; } break;
		case 9: if (v[x] != v[y]) pc += 2; break; case 10: I = a; break; case 11: pc = a + v[0]; break; case 12: v[x] = rand() & k; break;
		case 13: v[15] = sprite(v[x], v[y], op & 15); if (old) return; break;	/* the first one drew one thing in a picture */
		case 14: if (k == 0x9e) { if (down == (v[x] & 15)) pc += 2; } else if (k == 0xa1) { if (down != (v[x] & 15)) pc += 2; } else broken = "this is no program for CHIP-8"; break;
		default: switch (k) {
			case 7: v[x] = delay_; break; case 0x15: delay_ = v[x]; break; case 0x18: sound_ = v[x]; break; case 0x1e: I += v[x]; break; case 0x29: I = (v[x] & 15) * 5; break;
			case 10: if (!waits) { waits = 1; asked = -1; } if (asked < 0 && down >= 0 && down != before) asked = down; if (asked >= 0 && down != asked) { v[x] = asked; waits = 0; } else { pc -= 2; return; } break;	/* a key counts when it is let go */
			case 0x33: m[I & 4095] = v[x] / 100; m[(I + 1) & 4095] = v[x] / 10 % 10; m[(I + 2) & 4095] = v[x] % 10; break;
			case 0x55: for (t = 0; t <= x; t++) m[I++ & 4095] = v[t]; break; case 0x65: for (t = 0; t <= x; t++) v[t] = m[I++ & 4095]; break; default: broken = "this is no program for CHIP-8"; } break;
		}
	}
}
static void picture(int n) { steps(n); before = down; if (delay_) delay_--; if (sound_) sound_--; }
static int load_(const char *f) { FILE *p = fopen(f, "r"); int n; if (!p) return 0; n = fread(m + 512, 1, 3584, p); fclose(p); return n; }
static void begin(const char *f) { memset(m, 0, sizeof m); memset(v, 0, sizeof v); memset(scr, 0, sizeof scr); memcpy(m, font, 80); pc = 512; sp = I = delay_ = sound_ = waits = 0; down = before = asked = -1; broken = NULL; load_(f); }

static u32 tty_[15]; static void raw(int on) { u32 t[15]; if (!on) { ioctl(0, 0x5404, tty_); return; } if (ioctl(0, 0x5401, tty_)) return; memcpy(t, tty_, 60); t[0] &= ~0x500; t[3] &= ~11; ioctl(0, 0x5404, t); }
static int pix(u32 (*s)[2], int x, int y) { return s[y][x >> 5] >> (31 - (x & 31)) & 1; }
static void show(int all)	/* two lines of it are one of the screen; only what has changed is sent */
{
	static const char *const part[] = { " ", "\xe2\x96\x80", "\xe2\x96\x84", "\xe2\x96\x88" }; int x, y, at; if (all) printf("\033[0m\033[2J\033[38;5;120m");
	for (y = 0; y < 32; y += 2) for (x = 0, at = -1; x < 64; x++) { int a = pix(scr, x, y) | pix(scr, x, y + 1) << 1, b = pix(shown, x, y) | pix(shown, x, y + 1) << 1; if (a == b && !all) continue; if (at != x) printf("\033[%d;%dH", y / 2 + 2, x + 3); fputs(part[a], stdout); at = x + 1; }
	memcpy(shown, scr, sizeof scr);
}
static int key(void)	/* -1 nothing, 0 to 15, 16 leave, 17 again */
{
	static const char keys[] = "x123qweasdzc4rfv"; struct pollfd p = { 0, POLLIN, 0 }; char c, e[2]; const char *k; if (poll(&p, 1, 0) <= 0) return -1; if (read(0, &c, 1) != 1 || c == 3) return 16; if (c == 13) return 17; if (c == ' ') return 6;
	if (c == 27) { if (poll(&p, 1, 30) <= 0) return 16; if (read(0, e, 2) != 2) return -1; return e[1] == 'A' ? 5 : e[1] == 'B' ? 8 : e[1] == 'D' ? 7 : e[1] == 'C' ? 9 : -1; }
	c |= 32; k = strchr(keys, c); return k && c ? k - keys : -1;
}
static int game(const char *name, char *file, char *title, int *speed)	/* a line of games.txt: name, speed, title */
{ FILE *f = fopen(GAMES "games.txt", "r"); char l[160]; int n = 0; if (!f) return 0; while (fgets(l, sizeof l, f)) { char *a = strchr(l, '|'), *b = a ? strchr(a + 1, '|') : NULL; if (!b) continue; *a = *b = 0; b[strcspn(b + 1, "\n") + 1] = 0; if (!name) printf("  \033[1m%-16s\033[0m %s\n", l, b + 1); else if (!strcmp(l, name)) { sprintf(file, GAMES "%s.ch8", l); strncpy(title, b + 1, 99); *speed = atoi(a + 1); n = 1; } } fclose(f); return n; }

int main(int argc, char **argv)
{
	int i, speed = 0, given = 15, test = 0, hold = 0, k, x, y; const char *f = NULL, *keys = ""; static char file[80], title[100]; u32 next;
	for (i = 1; i < argc; i++) { if (!strcmp(argv[i], "-o")) old = 1; else if (!strcmp(argv[i], "-s") && i + 1 < argc) speed = atoi(argv[++i]); else if (!strcmp(argv[i], "-t") && i + 1 < argc) test = atoi(argv[++i]); else if (!strcmp(argv[i], "-k") && i + 1 < argc) keys = argv[++i]; else if (argv[i][0] == '-' || f) { printf("usage: chip8 [-s STEPS] [-o] [NAME | FILE.ch8]\n"); return 1; } else f = argv[i]; }
	if (!f) { game(NULL, NULL, NULL, NULL); printf("\nchip8 NAME plays one. Keys: 1234 qwer asdf zxcv, or the arrows and the space bar; Enter again, Esc leaves.\n"); return 0; }
	if (strlen(f) < 30 && game(f, file, title, &given)) f = file; else strncpy(title, f, 99);
	if (speed < 1) speed = given; if (speed > 5000) speed = 5000; begin(f); if (!load_(f)) { printf("chip8: %s: there is no such game, or it is empty\n", f); return 1; }
	if (test) {
		srand(5); for (i = 1; i <= test && !broken; i++) { while (*keys && atoi(keys) <= i) { const char *c = strchr(keys, ':'); if (!c || !c[1]) { keys = ""; break; } down = c[1] == '.' ? -1 : strtol((char[]){ c[1], 0 }, NULL, 16); keys = strchr(c, ','); keys = keys ? keys + 1 : ""; } picture(speed); }
		for (y = 0; y < 32; y++) { for (x = 0; x < 64; x++) putchar(pix(scr, x, y) ? '#' : '.'); putchar('\n'); } if (broken) printf("%s, at %03x\n", broken, pc - 2); return 0;
	}
	srand(micros()); raw(1); printf("\033[?1049h\033[?25l"); show(1); printf("\033[19;3H\033[0m\033[38;5;245m%s\033[20;3Harrows, space, 1234 qwer asdf zxcv   Enter again   Esc leaves\033[38;5;120m", title); next = millis();
	for (;;) {
		while ((k = key()) >= 0) { if (k >= 16) break; if (k != down) before = down; down = k; hold = 9; }	/* a terminal does not say when a key is let go */
		if (k == 16) break; if (k == 17) begin(f); if (hold && !--hold) down = -1;
		if (sound_ == 1) putchar(7); picture(speed); show(0); if (broken) { printf("\033[19;3H\033[0m%s, at %03x. Esc leaves\033[K", broken, pc - 2); fflush(stdout); do k = key(), usleep(50000); while (k < 16); if (k == 16) break; begin(f); show(1); }
		fflush(stdout); next += 17; i = next - millis(); if (i > 0) usleep(i * 1000); else if (i < -200) next = millis();
	}
	printf("\033[0m\033[?25h\033[?1049l"); fflush(stdout); raw(0); return 0;
}
