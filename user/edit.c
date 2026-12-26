/* edit FILE: a small full-screen editor. The text is one block in RAM; the terminal is redrawn
 * from the line that changed. UTF-8 is understood as far as the cursor needs it. */
#include "pico.h"
struct termios { u32 i, o, c, l; u8 line, cc[19]; };
static char *t, *clip;			/* text, cut lines */
static u32 n, room, cur, top, left, rows, cols, want, nclip, dirty, full;
static const char *note, *path;

static int key(void)
{
	u8 c, d[4]; int i;
	if (sys(NR_read, 0, &c, 1) != 1) return -1;
	if (c != 27) return c;
	for (i = 0; i < 3 && sys(NR_read, 0, d + i, 1) == 1; i++) if (i && ((d[i] | 32) >= 'a' || d[i] == '~')) break;
	c = d[1];
	if (c >= '0' && c <= '9') return 256 + (c == '3' ? 'X' : c == '5' ? 'U' : c == '6' ? 'V' : c == '1' || c == '7' ? 'H' : 'F');
	return 256 + c;
}
static int cont(u32 i) { return i < n && (t[i] & 0xc0) == 0x80; }	/* middle of a character */
static u32 begin(u32 i) { while (i && t[i - 1] != '\n') i--; return i; }
static u32 end(u32 i) { while (i < n && t[i] != '\n') i++; return i; }
static u32 col(u32 i) { u32 c = 0, k; for (k = begin(i); k < i; k++) if (t[k] == '\t') c = (c | 7) + 1; else if (!cont(k)) c++; return c; }
static u32 at(u32 line, u32 c)		/* position in a line that is closest to a column */
{ u32 x = 0; for (; line < n && t[line] != '\n' && x < c; line++) { if (t[line] == '\t') x = (x | 7) + 1; else x++; while (cont(line + 1)) line++; } return line; }
static u32 up(u32 i) { i = begin(i); return i ? begin(i - 1) : 0; }
static u32 down(u32 i) { i = end(i); return i < n ? i + 1 : begin(i); }

static void draw_line(u32 row, u32 i)
{
	u32 x = 0, w;
	pf("\033[%u;1H", row + 1);
	for (; i < n && t[i] != '\n' && x < left + cols; i++) {
		w = t[i] == '\t' ? 8 - (x & 7) : 1;
		if (cont(i)) { if (x > left) pc(t[i]); continue; }
		if (x >= left) { if (t[i] == '\t') { u32 k; for (k = 0; k < w && x + k < left + cols; k++) pc(' '); } else pc((u8)t[i] < 32 || t[i] == 127 ? '?' : t[i]); }
		x += w;
	}
	ps("\033[K");
}
static void draw(void)
{
	u32 r, i, y = 0, x = col(cur), l;
	l = x < cols - 1 ? 0 : (x - cols / 2) / 8 * 8; if (l != left) left = l, full = 1;
	if (cur < top) top = begin(cur), full = 1;
	for (i = top; ; y++) { u32 e = end(i); if (cur <= e || e >= n) break; i = e + 1; }
	for (; y >= rows - 1; y--) top = down(top), full = 1;
	ps("\033[?25l");
	if (full) for (i = top, r = 0; r < rows - 1; r++) { if (i <= n && (r == 0 || i)) { draw_line(r, i); i = end(i); i = i < n ? i + 1 : n + 1; } else pf("\033[%u;1H\033[K", r + 1); }
	else draw_line(y, begin(cur));
	full = 0;
	for (i = 0, l = 1; i < cur; i++) l += t[i] == '\n';
	pf("\033[%u;1H\033[7m %s%s  line %u  %s\033[K\033[0m\033[%u;%uH\033[?25h", rows, path, dirty ? " *" : "", l, note ? note : "^S save  ^Q quit  ^K cut line  ^U paste  ^F find", y + 1, x - left + 1);
	note = NULL; flush();
}
static int insert(const char *s, u32 k)
{
	if (n + k > room) {
		long b = sys(NR_mmap2, 0, room * 2, 3, 0x22, -1, 0);
		if ((u32)b > 0xfffff000u) { note = "out of memory"; return -1; }
		memcpy((char *)b, t, n); sys(91, t, room); t = (char *)b; room *= 2;
	}
	memmove(t + cur + k, t + cur, n - cur); memcpy(t + cur, s, k); n += k; cur += k; dirty = 1; return 0;
}
static void cut(u32 a, u32 b) { memmove(t + a, t + b, n - b); n -= b - a; cur = a; dirty = 1; }
static int ask(const char *q, char *b, u32 max)
{
	u32 k = 0; int c;
	for (;;) {
		b[k] = 0; pf("\033[%u;1H\033[7m %s%s\033[K\033[0m", rows, q, b); flush();
		c = key(); if (c == '\r' || c == '\n') return k; if (c < 0 || c == 27 || c == 3 || c == 17) return 0;
		if ((c == 8 || c == 127) && k) k--; else if (c >= 32 && c < 256 && c != 127 && k < max - 1) b[k++] = c;
	}
}
static int save(void)	/* a new file takes the old one's place, so a power cut cannot lose both */
{
	char tmp[128]; u32 l = strlen(path), k; long r = 0; int fd;
	if (l > 120) return -36;
	memcpy(tmp, path, l); memcpy(tmp + l, ".new", 5);
	if ((fd = sys(NR_open, tmp, 01101, 0644)) < 0) return fd;
	for (k = 0; k < n && (r = sys(NR_write, fd, t + k, n - k)) > 0; k += r) ;
	sys(NR_close, fd);
	if (r >= 0) r = sys(NR_rename, tmp, path); else sys(NR_unlink, tmp);
	if (r >= 0) dirty = 0;
	return r < 0 ? r : 0;
}
int edit_main(int c, char **v)
{
	struct termios old, raw; struct stat64 st; u16 ws[4] = { 0 }; char find[40] = ""; int fd, k; long r; u32 i, moved;
	if (c != 2) { ps("usage: edit FILE\n"); return 1; }
	if (sys(NR_ioctl, 0, 0x5401, &old) < 0) return fail("edit", 25);
	path = v[1]; room = 4096; fd = sys(NR_open, path, 0, 0);
	if (fd >= 0) { sys(NR_stat64, path, &st); if (ISDIR(st.mode)) return fail(path, 21); while (room < (u32)st.size + 1024) room *= 2; }
	else if (fd != -2) return fail(path, fd);
	else note = "new file";
	r = sys(NR_mmap2, 0, room, 3, 0x22, -1, 0); if ((u32)r > 0xfffff000u) return fail(path, r);
	t = (char *)r; r = sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0); if ((u32)r > 0xfffff000u) return fail(path, r); clip = (char *)r;
	if (fd >= 0) { while (n < room && (r = sys(NR_read, fd, t + n, room - n)) > 0) n += r; sys(NR_close, fd); }
	sys(NR_ioctl, 0, 0x5413, ws); rows = ws[0] ? ws[0] : 24; cols = ws[1] ? ws[1] : 80;
	raw = old; raw.i = 0; raw.l = 0; raw.cc[6] = 0; raw.cc[5] = 3; sys(NR_ioctl, 0, 0x5402, &raw);
	if (!ws[0]) {	/* a serial line does not know its size: the far corner's position tells */
		char a[16]; u32 k = 0; const char *p; ps("\033[999;999H\033[6n"); flush();
		while (k < 15 && (r = sys(NR_read, 0, a + k, 1)) == 1 && a[k++] != 'R') ;
		a[k] = 0; if ((p = strchr(a, '['))) { u32 h = num(p + 1, &p); if (*p == ';' && h >= 5) { rows = h; h = num(p + 1, &p); if (h >= 20) cols = h; } }
	}
	raw.cc[6] = 1; raw.cc[5] = 0; sys(NR_ioctl, 0, 0x5402, &raw);
	for (full = 1; ; ) {
		draw(); moved = 1; k = key();
		if (k < 0) break;
		if (k == 17 || k == 24) {	/* ^Q ^X */
			if (dirty) { char a[4]; ask("save the changes? (y/n) ", a, 4); full = 1; if (a[0] != 'y' && a[0] != 'n') continue; if (a[0] == 'y' && (k = save()) < 0) { note = "could not save here (/tmp and /data can be written)"; continue; } }
			break;
		}
		if (k == 19) { note = (k = save()) < 0 ? "could not save here (/tmp and /data can be written)" : "saved"; }
		else if (k == 256 + 'A' || k == 256 + 'B' || k == 256 + 'U' || k == 256 + 'V') {
			u32 step = k >= 256 + 'U' ? rows - 2 : 1;
			for (; step--; ) { i = k == 256 + 'A' || k == 256 + 'U' ? up(cur) : down(cur); if (k == 256 + 'A' || k == 256 + 'U' ? begin(cur) == 0 : i == begin(cur)) break; cur = at(i, want); }
			moved = 0;
		}
		else if (k == 256 + 'C') { if (cur < n) do cur++; while (cont(cur)); }
		else if (k == 256 + 'D') { if (cur) do cur--; while (cur && cont(cur)); }
		else if (k == 1 || k == 256 + 'H') cur = begin(cur);
		else if (k == 5 || k == 256 + 'F') cur = end(cur);
		else if (k == 127 || k == 8 || k == 256 + 'X') {
			u32 b = cur; if (k == 256 + 'X') { if (b == n) continue; do b++; while (cont(b)); } else { if (!cur) continue; do cur--; while (cur && cont(cur)); }
			for (i = cur; i < b; i++) if (t[i] == '\n') full = 1;
			cut(cur, b);
		}
		else if (k == 11) {	/* ^K, repeated: collects lines */
			u32 a = begin(cur), b = end(cur); static u32 where = ~0u; if (b < n) b++; if (b == a) continue;
			if (where != a) nclip = 0;
			if (nclip + b - a <= 4096) memcpy(clip + nclip, t + a, b - a), nclip += b - a;
			cut(a, b); where = a; full = 1;
		}
		else if (k == 21) { cur = begin(cur); if (nclip) insert(clip, nclip); full = 1; }
		else if (k == 6) {
			char b[40]; if ((r = ask("find: ", b, 40))) memcpy(find, b, r + 1); r = strlen(find);
			for (i = 1; r && i <= n; i++) { u32 p = (cur + i) % (n + 1); if (p + r <= n && !strncmp(t + p, find, r)) { cur = p; break; } }
			if (r && i > n) note = "not found";
			full = 1;
		}
		else if (k == 12) full = 1;
		else if (k == '\r' || k == '\n') { insert("\n", 1); full = 1; }
		else if (k == '\t' || (k >= 32 && k < 256)) { char ch = k; insert(&ch, 1); if (k >= 0xc0) { int more = k >= 0xf0 ? 3 : k >= 0xe0 ? 2 : 1; while (more-- && (k = key()) >= 0) { ch = k; insert(&ch, 1); } } }
		if (moved) want = col(cur);
	}
	pf("\033[%u;1H\033[K", rows); sys(NR_ioctl, 0, 0x5402, &old); return 0;
}
