/* less, also as more: a pager for files and pipes */
#include "pico.h"
static int kfd; static u8 chop; static const char *mark;	/* what was searched for: it is shown reversed */ static u16 seen[2];	/* the window's size */
static int key(void)
{
	u8 c, d = 0; int i; struct { int fd; short ev, re; } p = { kfd, 1, 0 };
	while (sys(NR_poll, &p, 1, 400) == 0) { u16 w[4] = { 0 }; sys(NR_ioctl, 1, 0x5413, w); if (w[1] && (w[0] != seen[0] || w[1] != seen[1])) return -2; }
	if (sys(NR_read, kfd, &c, 1) != 1) return -1;
	if (c != 27) return c;
	for (i = 0; i < 3 && sys(NR_poll, &p, 1, 60) > 0 && sys(NR_read, kfd, &d, 1) == 1; i++) if (i && ((d | 32) >= 'a' || d == '~')) break; else if (i) c = d;
	return !i ? 27 : d == 'A' ? 'k' : d == 'B' ? 'j' : d == 'H' ? 'g' : d == 'F' ? 'G' : d == '~' ? c == '5' ? 'b' : c == '6' ? 'f' : c == '1' ? 'g' : 'G' : 0;
}
/* The start of the screen row after the one at i: long lines are folded. */
static u32 fold(const char *t, u32 n, u32 i, u32 cols, int show)
{
	u32 x = 0, m = show && mark ? strlen(mark) : 0, end = 0;
	for (; i < n && t[i] != '\n'; i++) {
		u32 w = t[i] == '\t' ? 8 - (x & 7) : ((u8)t[i] & 0xc0) != 0x80;
		if (t[i] == '\r') continue;
		if (t[i] == 27 && t[i + 1] == '[') { u32 k = i; i += 2; while (i < n && (t[i] | 32) < 'a') i++; if (show) for (; k <= i && k < n; k++) pc(t[k]); continue; }	/* colors take no room */
		if (x + w > cols) { if (chop) while (i < n && t[i] != '\n') i++; break; }
		if (m && !end && i + m <= n && !strncmp(t + i, mark, m)) ps("\033[7m"), end = i + m; else if (end && i >= end) { ps("\033[27m"); end = 0; if (i + m <= n && !strncmp(t + i, mark, m)) ps("\033[7m"), end = i + m; }
		if (show) { if (t[i] == '\t') { u32 k = w; while (k--) pc(' '); } else pc((u8)t[i] < 32 || t[i] == 127 ? '?' : t[i]); }
		x += w;
	}
	if (end) ps("\033[27m"); if (show && x < cols) ps("\033[K");
	return i < n && t[i] == '\n' ? i + 1 : i;
}
static u32 back(const char *t, u32 n, u32 i, u32 cols)	/* the row before the one at i */
{
	u32 s, k; if (!i) return 0;
	for (s = i - 1; s && t[s - 1] != '\n'; s--) ;
	while ((k = fold(t, n, s, cols, 0)) < i) s = k;
	return s;
}
int less_main(int c, char **v)
{
	char *t, find[40] = ""; u32 n, room, top = 0, rows, cols, i, r, k, draw = 1; int f = 0, fi = 0, key_, hits; struct termios was, raw; u16 ws[4] = { 0 }; const char *note = NULL;
	u32 o = opts(&c, &v, "NRSXFir", NULL); chop = !!(o & 4);
	if (!term(1, NULL)) { if (c) { char *a[12]; a[0] = "cat"; for (r = 0; r < (u32)c && r < 10; r++) a[r + 1] = v[r]; a[r + 1] = NULL; return run(a); } { long m; while ((m = sys(NR_read, 0, scratch, 1024)) > 0) sys(NR_write, 1, scratch, m); } return 0; }
	if (!c && term(0, NULL)) return usage();
	if (c) kfd = 0; else if ((kfd = sys(NR_open, "/dev/tty", 0, 0)) < 0) return fail("/dev/tty", kfd);
open:	if (c && (f = sys(NR_open, v[fi], 0, 0)) < 0) return fail(v[fi], f);
	{ struct stat64 st; if (c && sys(197, f, &st) >= 0 && ISDIR(st.mode)) return fail(v[fi], 21); }
	t = readall(f, &n, &room); if (c) sys(NR_close, f);
	if (!t) return fail(c ? v[fi] : "standard input", 12);
	sys(NR_ioctl, kfd, 0x5401, &was); raw = was; raw.l &= ~(1 | 2 | 8); raw.i &= ~0x100; raw.cc[6] = 1; raw.cc[5] = 0; sys(NR_ioctl, kfd, 0x5402, &raw);
	for (top = 0, draw = 1; ; ) {
		if (draw) sys(NR_ioctl, 1, 0x5413, ws), memcpy(seen, ws, 4), rows = (ws[0] ? ws[0] : 24) - 1, cols = ws[1] ? ws[1] : 80;
		if (draw) { ps("\033[H"); for (i = top, r = 0; r < rows; r++) { pf("\033[%u;1H", r + 1); if (i < n) i = fold(t, n, i, cols, 1); else ps("~\033[K"); } }
		else for (i = top, r = 0; r < rows && i < n; r++) i = fold(t, n, i, cols, 0);
		draw = 0; pf("\033[%u;1H", rows + 1);
		if (note) pf("\033[7m%s\033[0m", note); else if (i >= n) ps("\033[7m(END)\033[0m"); else if (c) pf("\033[7m%s %u%%\033[0m", v[fi], i / ((n + 99) / 100)); else ps(":");
		ps("\033[K"); note = NULL; flush();
		if ((key_ = key()) == -2) { draw = 1; continue; }
		if (key_ < 0 || key_ == 'q' || key_ == 'Q' || key_ == 3) break;
		if (key_ == ' ' || key_ == 'f' || key_ == 6 || key_ == 22) { if (i < n) top = i, draw = 1; }
		else if (key_ == 'd' || key_ == 4) { for (k = rows / 2; k-- && i < n; i = fold(t, n, i, cols, 0)) top = fold(t, n, top, cols, 0); draw = 1; }
		else if (key_ == 'j' || key_ == '\r' || key_ == '\n' || key_ == 'e') { if (i < n) top = fold(t, n, top, cols, 0), draw = 1; }
		else if (key_ == 'k' || key_ == 'y') { top = back(t, n, top, cols); draw = 1; }
		else if (key_ == 'b' || key_ == 2 || key_ == 'u' || key_ == 21) { for (k = key_ == 'u' || key_ == 21 ? rows / 2 : rows; k-- && top; ) top = back(t, n, top, cols); draw = 1; }
		else if (key_ == 'g' || key_ == '<') top = 0, draw = 1;
		else if (key_ == 'G' || key_ == '>') { for (top = n, k = rows; k-- && top; ) top = back(t, n, top, cols); draw = 1; }
		else if (key_ == '/' || key_ == 'n' || key_ == 'N') {
			if (key_ == '/') { for (k = 0; ; ) { find[k] = 0; pf("\033[%u;1H/%s\033[K", rows + 1, find); flush(); f = key(); if (f == '\r' || f == '\n') break; if (f < 0 || f == 27 || f == 3) { k = 0; break; } if (f == 127 || f == 8) { if (k) k--; } else if (f >= 32 && k < 39) find[k++] = f; } find[k] = 0; if (!k) continue; }
			if (!find[0]) continue; mark = find;
			for (hits = 0, k = strlen(find), i = top; !hits; ) {
				if (key_ == 'N') { if (!i) break; i--; } else if (++i > n) break;
				if (i + k <= n && !strncmp(t + i, find, k)) { u32 s = i; while (s && t[s - 1] != '\n') s--; if (key_ == 'N' ? s < top : s > top || (key_ == '/' && s >= top && i > top)) { top = s; hits = 1; } }
			}
			if (hits) draw = 1; else note = "Pattern not found";
		}
		else if (key_ == 'h') note = "space/b page, j/k line, g/G ends, /text n N search, q quits";
		else if (key_ == ':' && c > 1) { key_ = key(); if ((key_ == 'n' && fi + 1 < c) || (key_ == 'p' && fi)) { fi += key_ == 'n' ? 1 : -1; sys(NR_munmap, t, room); sys(NR_ioctl, kfd, 0x5402, &was); goto open; } }
		else if (key_ == 'r' || key_ == 12) draw = 1;
	}
	pf("\033[%u;1H\033[K", rows + 1); flush(); sys(NR_ioctl, kfd, 0x5402, &was); return 0;
}
