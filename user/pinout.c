/* pinout: the Pico 2 W from above, with the names of its pins, what they can do and how they are now. Included by tools.c. */
#include "pinfun.h"
static int pin_now(int p, char *b)	/* what it is used for; 1 when it is high */
{
	u32 f = R32(IO_BANK0 + p * 8 + 4) & 31; int out = R32(SIO + 0x30) >> p & 1, hi = (out ? R32(SIO + 0x10) : levels()) >> p & 1; b[0] = 0;
	if (f == 5) memcpy(b, out ? hi ? "out 1" : "out 0" : hi ? "in 1" : "in 0", 6); else if (p >= 26 && f == 31 && !(R32(PADS_BANK0 + 4 + p * 4) & 0x40)) memcpy(b, "analog", 7); else if (f != 31) func(b, p, f); return hi;
}
static void gap(int n) { while (n-- > 0) pc(' '); }
#define BOARD "\033[48;5;22;97m"
static void pin_side(int n, int left, int tty, int wide)	/* one half of a row */
{
	int p = header[n - 1], hi, i; char now[12], x[3][12], g[10] = "GP"; const char *c;
	if (p < 0) {
		const char *s = power + 8 * (-p - 1); for (i = 0; i < 8 && s[i]; i++) g[i] = s[i]; g[i] = 0; c = !tty ? "" : p == -1 || p == -3 ? "\033[38;5;245m" : "\033[38;5;203m";
		if (left) gap(wide ? 35 : 25), pf("%s%4s%s %2d ", c, g, tty ? BOARD : "", n); else pf(" %-2d%s %s%s", n, tty ? "\033[0m" : "", c, g); if (tty && !left) ps("\033[0m"); return; }
	i = 2; if (p > 9) g[i++] = '0' + p / 10; g[i++] = '0' + p % 10; g[i] = 0; hi = pin_now(p, now); func(x[0], p, 2); func(x[1], p, 3); func(x[2], p, p > 25 ? 12 : 4); c = !tty ? "" : *now ? hi ? "\033[1;38;5;114m" : "\033[1;38;5;80m" : "\033[1m";
	if (left) { if (tty) ps("\033[38;5;245m"); if (wide) pf("%-9s ", x[0]); pf("%-8s %-6s ", x[1], x[2]); pf("%s%s%8s %4s", tty ? "\033[0m" : "", c, now, g); pf("%s %2d ", tty ? "\033[0m" BOARD : "", n); }
	else { pf(" %-2d%s %s%-4s %-8s", n, tty ? "\033[0m" : "", c, g, now); if (tty) ps("\033[0;38;5;245m"); pf(" %-6s %s", x[2], x[1]); if (wide) pf(" %s", x[0]); if (tty) ps("\033[0m"); }
}
int pinout_main(int c, char **v)	/* pinout [PIN] */
{
	static const char mid[] = "  \xe2\x94\x94\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x98  \0 \xe2\x97\x8f LED   \0 BOOTSEL \0         \0         \0         \0 \xe2\x94\x8c\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x90 \0 \xe2\x94\x82RP   \xe2\x94\x82 \0 \xe2\x94\x82 2350\xe2\x94\x82 \0"
		" \xe2\x94\x94\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x98 \0         \0         \0         \0         \0 \xe2\x94\x8c\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x90 \0 \xe2\x94\x82Wi-Fi\xe2\x94\x82 \0 \xe2\x94\x94\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x98 \0         \0         \0         ";
	static const char use[] = "\1displays, SD cards\0\2serial port: uart\0\3sensors, small displays: i2c\0\4brightness, tones, servos: pwm\0\6programs of the PIO, such as colour LEDs\0\7the same\0\10the same\0\13the same serial port on other pins\0\14voltage, 0 to 3.3 V: adc, scope\0";
	int i, tty = term(1, NULL), wide = !tty || width(1) > 95, p = 0; char b[12]; const char *s; if (c > 2) return usage();
	if (c > 1) {
		s = v[1] + 2 * ((v[1][0] | 32) == 'g'); if (*s < '0' || *s > '9' || (p = num(s, NULL)) > 28 || (p > 22 && p < 26)) return bad("the pin must be 0-22 or 26-28");
		for (i = 0; header[i] != p; i++) ; pf("GP%d, number %d on the board", p, i + 1); pin_now(p, b); pf(b[0] ? ", now: %s\n" : ", not in use\n", b); for (s = use; *s; s += strlen(s) + 1) { func(b, p, *s); if (b[0]) pf("  %-10s%s\n", b, s + 1); } return 0; }
	gap(wide ? 39 : 29); pf("%s     \xe2\x94\x8c\xe2\x94\x80USB\xe2\x94\x80\xe2\x94\x90    %s\n", tty ? BOARD : "", tty ? "\033[0m" : "");
	for (i = 0, s = mid; i < 20; i++, s += strlen(s) + 1) { pin_side(i + 1, 1, tty, wide); ps(s); pin_side(40 - i, 0, tty, wide); pc('\n'); } return 0;
}
