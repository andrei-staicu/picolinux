/* oled: a display of 128 x 64 points with an SSD1306 (or SH1106) on the I2C pins, as a small terminal: 21 letters
 * by 8 lines. What is on it is kept in the memory of the display alone, so every call begins with an empty one
 * except `oled at`. Included by tools.c, after io.c. */
static const u8 font5[95][5] = {	/* columns, the lowest bit is the top */
#include "font5.h"
};
static u32 oaddr;
static int ocmd(const char *b, u32 n)	/* commands: a zero ahead, then bytes */
{ u32 i; int r; i2c_to(oaddr); r = i2c_step(0); for (i = 0; i < n && r >= 0; i++) r = i2c_step((u8)b[i] | (i + 1 == n ? 1 << 9 : 0)); return r; }
static int orow(u32 row, u32 x, const u8 *b, u32 n)	/* a line of 8 points in height */
{ char c[3]; u32 i; int r; c[0] = 0xb0 | row; c[1] = x & 15; c[2] = 0x10 | x >> 4; if (ocmd(c, 3) < 0) return -1; i2c_to(oaddr); r = i2c_step(0x40); for (i = 0; i < n && r >= 0; i++) r = i2c_step(b[i] | (i + 1 == n ? 1 << 9 : 0)); return r; }
static int oline(u32 row, const char *t, int big, int part)	/* text; big: twice the size, over two rows */
{
	u8 b[128]; u32 i, x, k, half; memset(b, 0, sizeof b);
	for (half = 0; half < (big ? 2u : 1u); half++) {
		memset(b, 0, sizeof b);
		for (x = i = 0; t[i] && x < 126; i++) for (k = 0; k < 6; k++) {
			u8 c = t[i], v = k < 5 && c >= 32 && c < 127 ? font5[c - 32][k] : 0;
			if (!big) { if (x < 128) b[x++] = v; continue; }
			{ u32 w = 0, j; for (j = 0; j < 8; j++) if (v >> j & 1) w |= 3 << 2 * j; if (x < 127) b[x] = b[x + 1] = w >> 8 * half; x += 2; }
		}
		if (orow(row + half, 0, b, part ? x : 128) < 0) return -1;
	}
	return 0;
}
int oled_main(int c, char **v)
{
	static const char on[] = "\xae\xd5\x80\xa8\x3f\xd3\x00\x40\x8d\x14\x20\x02\xa1\xc8\xda\x12\x81\x7f\xd9\xf1\xdb\x40\xa4\xa6\xaf";
	const char *a[1] = { "0x3c" }; u32 f = opts(&c, &v, "ka:b", a), i, n, row, big = f >> 2 & 1; char (*l)[22] = (void *)scratch; int ch, esc, dirty;
	oaddr = num(a[0], NULL); if ((ib = i2c_setup()) == 0) return 1;
	R32(ib + 0x6c) = 0; R32(ib + 0x1c) = 130; R32(ib + 0x20) = 245; R32(ib + 0xa0) = 14; R32(ib + 0x7c) = 30;	/* 400 kHz */
	if (ocmd(on, sizeof on - 1) < 0) return bad("no display answers; i2c scan shows what is there (SDA on GP4, SCL on GP5, or SDA=pin)");
	if (c == 1 && !strcmp(v[0], "off")) return ocmd("\xae", 1) < 0;
	if (c == 1 && (!strcmp(v[0], "invert") || !strcmp(v[0], "normal"))) return ocmd(v[0][0] == 'i' ? "\xa7" : "\xa6", 1) < 0;
	if (c > 2 && !strcmp(v[0], "at")) { row = num(v[1], NULL) & 7; for (n = 0, i = 2; i < (u32)c; i++) { u32 k = strlen(v[i]); if (n + k > 100) break; memcpy(scratch + n, v[i], k); n += k; scratch[n++] = ' '; } scratch[n ? n - 1 : 0] = 0; return oline(row, scratch, big, 0) < 0; }
	for (i = 0; i < 8; i++) oline(i, "", 0, 0);
	if (c == 1 && !strcmp(v[0], "clear")) return 0;
	if (c == 1 && !strcmp(v[0], "img")) {	/* a picture of 128 x 64 from `img`, light points on; coarse steps of gray by a pattern */
		static const u8 dither[] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; u8 *b = (u8 *)scratch + 1024; u32 d[3] = { 0 }, w, h, k, x, y, at = 0, got = 0; char ch = 0;
		if (sys(NR_read, 0, b, 2) != 2 || b[0] != 'P' || b[1] != '5') return bad("a P5 picture is needed: img FILE blur > /tmp/x; oled img < /tmp/x");
		for (k = 0; k < 3; k++) {
			do { if (sys(NR_read, 0, &ch, 1) != 1) return 1; if (ch == '#') while (ch != '\n' && sys(NR_read, 0, &ch, 1) == 1) ; } while (ch < '0');
			do d[k] = d[k] * 10 + ch - '0'; while (sys(NR_read, 0, &ch, 1) == 1 && ch >= '0' && ch <= '9');
		}
		w = d[0]; h = d[1]; if (!w || !h || d[2] > 255 || w > 4096 || h > 4096) return bad("not a picture it can show");
		memset(scratch, 0, 1024);
		for (y = 0; y < h; y++) for (x = 0; x < w; x++) { if (at == got) { long r = sys(NR_read, 0, b, 512); if (r <= 0) goto out; got = r; at = 0; } k = b[at++]; { u32 s = w * 64 > h * 128 ? w * 256 / 128 : h * 256 / 64, X = x * 256 / s + (128 - w * 256 / s) / 2, Y = y * 256 / s + (64 - h * 256 / s) / 2; if (X < 128 && Y < 64) { u8 *t = (u8 *)scratch + Y / 8 * 128 + X, z = 1 << Y % 8; if (k * 17 / 256 > dither[Y % 4 * 4 + X % 4]) *t |= z; else *t &= ~z; } } }
	out:	for (i = 0; i < 8; i++) if (orow(i, 0, (u8 *)scratch + 128 * i, 128) < 0) return 1;
		return 0;
	}
	if (c) { for (n = i = 0; i < (u32)c; i++) { u32 k = strlen(v[i]); if (n + k > 300) break; memcpy(scratch + 400 + n, v[i], k); n += k; scratch[400 + n++] = ' '; } scratch[400 + (n ? n - 1 : 0)] = 0;
		for (row = 0, i = 400; scratch[i] && row < 8; row += 1 + big) { char t[22]; u32 k = 0, w = big ? 10 : 21; while (scratch[i] && scratch[i] != '\n' && k < w && strncmp(scratch + i, "\\n", 2)) t[k++] = scratch[i++]; i += scratch[i] == '\n' ? 1 : strncmp(scratch + i, "\\n", 2) ? 0 : 2; t[k] = 0; oline(row, t, big, 0); } return 0; }
	/* a terminal for standard input: the last eight lines stay */
	memset(l, 0, 8 * 22); row = n = 0; esc = dirty = 0;
	for (;;) {
		struct { int fd; short ev, re; } p = { 0, 1, 0 }; if (dirty && sys(NR_poll, &p, 1, 0) <= 0) { for (i = 0; i < 8; i++) if (dirty >> i & 1) oline(i, l[i], 0, 0); dirty = 0; }
		{ u8 k; if (sys(NR_read, 0, &k, 1) != 1) break; ch = k; }
		if (esc) { if (esc == 1 && ch != '[') esc = 0; else if (esc == 2 && (ch | 32) >= 'a' && (ch | 32) <= 'z') { esc = 0; if (ch == 'J' || ch == 'H') memset(l, 0, 8 * 22), row = n = 0, dirty = 255; } else esc = 2; continue; }
		if (ch == 27) { esc = 1; continue; }
		if (ch == '\r') { n = 0; continue; }
		if (ch == '\t') ch = ' ';
		if (ch == '\n' || n == 21) { if (++row == 8) memmove(l[0], l[1], 7 * 22), row = 7, dirty = 255; memset(l[row], 0, 22); n = 0; dirty |= 1 << row; if (ch == '\n') continue; }
		if (ch < 32) continue;
		for (i = strlen(l[row]); i < n; i++) l[row][i] = ' '; l[row][n++] = ch; dirty |= 1 << row;
	}
	for (i = 0; i < 8; i++) if (dirty >> i & 1) oline(i, l[i], 0, 0);
	return 0;
}
