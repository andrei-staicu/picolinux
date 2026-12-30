/* nano and vi: one small full-screen editor with two sets of keys. The text is one block in RAM; the
 * screen is redrawn from the line that changed. UTF-8 is understood as far as the cursor needs it. */
#include "pico.h"
static char *t, *clip, *old;		/* text, cut lines, the text before the last change */
static u32 n, room, cur, top, left, rows, cols, want, nclip, dirty, full, oldn, oldcur, oldroom;
static u8 vi, ins, r0, nr;		/* vi keys; inserting; rows above the text; rows of text */
static const char *note; static char *path;
#define find scratch			/* what was searched for, 40 */
#define msg (scratch + 64)		/* a note with a number in it, 32 */

/* vi's dot: the keys of the command under way, and those of the last one that changed the text */
#define REC 96u
#define rec ((u16 *)(scratch + 128))
#define last ((u16 *)(scratch + 128 + 2 * REC))
static u8 nrec, nlast, play, redo, changed;
static int key1(void);
static int resized(void)
{
	u16 ws[4] = { 0 }; u32 r = rows, c = cols; sys(NR_ioctl, 0, 0x5413, ws); rows = ws[0] > 4 ? ws[0] : 24; cols = ws[1] > 19 ? ws[1] : 80;
	r0 = vi ? 0 : 1; nr = vi ? rows - 1 : rows - (rows > 9 ? 4 : 2); if (r == rows && c == cols) return 0;
	full = 1; return 1;
}
static int key(void)
{
	int k; if (play) { k = last[nlast - play]; play--; return k; }
	k = key1(); if (vi && nrec < REC && k != -2) rec[nrec++] = k; return k;
}
static int key1(void)
{
	u8 c, d[4]; int i; struct { int fd; short ev, re; } p = { 0, 1, 0 };
	while (sys(NR_poll, &p, 1, 400) == 0) if (resized()) return -2;	/* look now and then whether the window changed */
	if (sys(NR_read, 0, &c, 1) != 1) return -1;
	if (c != 27) return c;
	for (i = 0; i < 3 && sys(NR_poll, &p, 1, 60) > 0 && sys(NR_read, 0, d + i, 1) == 1; i++) if (i ? (d[i] | 32) >= 'a' || d[i] == '~' : d[0] != '[' && d[0] != 'O') { i++; break; }
	if (!i) return 27;
	if (i == 1) return 512 + (d[0] | 32);	/* Alt */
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
static u32 next(u32 i) { if (i < n) do i++; while (cont(i)); return i; }
static u32 prev(u32 i) { if (i) do i--; while (i && cont(i)); return i; }
static u32 lineno(u32 p) { u32 i, l = 1; for (i = 0; i < p; i++) l += t[i] == '\n'; return l; }
static u32 linepos(u32 l) { u32 i = 0; for (; l > 1 && end(i) < n; l--) i = end(i) + 1; return i; }

/* Colours for programs: 1 those with # for comments, 2 those with //. A line is looked at by itself. */
static int language(void)
{
	static const char e[] = ".lyne\0" ".py\0 " ".sh\0 " ".c\0  " ".h\0  " ".js\0 "; u32 i, l = path ? strlen(path) : 0, k; for (i = 0; i < 6; i++) if ((k = strlen(e + (i ? 6 + 5 * (i - 1) : 0))) < l && !strcmp(path + l - k, e + (i ? 6 + 5 * (i - 1) : 0))) return i < 3 ? 1 : 2;
	return n > 2 && t[0] == '#' && t[1] == '!';
}
static int letter(int c) { return (c | 32) >= 'a' && (c | 32) <= 'z' ? 1 : c == '_' || (c >= '0' && c <= '9'); }
static int keyword(const char *s, u32 l) { static const char k[] = " if else elif for forever stop except try record module while in def return every when repeat and or not print import from break continue true false True False None then fi do done case esac echo int char const static struct void unsigned default switch exit "; char b[14]; if (l > 11) return 0; b[0] = ' '; memcpy(b + 1, s, l); b[l + 1] = ' '; b[l + 2] = 0; return strstr(k, b) != NULL; }
static void draw_line(u32 row, u32 i)
{
	u32 x = 0, w, word = 0; int ty = language(), str = 0, c = 0, now = 0;	/* c: the colour, 0 none, 1 comment, 2 text, 3 number, 4 keyword */
	pf("\033[%u;1H", row + r0 + 1);
	for (; i < n && t[i] != '\n' && x < left + cols; i++) {
		w = t[i] == '\t' ? 8 - (x & 7) : 1;
		if (cont(i)) { if (x > left) pc(t[i]); continue; }
		if (ty && c != 1) {
			if (str) { if (str < 0) str = c = 0; else if (t[i] == str && t[i - 1] != '\\') str = -1; }
			if (!str) { if (ty == 1 ? t[i] == '#' && (!i || t[i - 1] <= ' ') : t[i] == '/' && i + 1 < n && (t[i + 1] == '/' || t[i + 1] == '*')) c = 1; else if (t[i] == '"' || t[i] == '\'') str = t[i], c = 2; else if (i >= word) { c = 0; if (letter(t[i])) { u32 k = i; while (k < n && letter(t[k])) k++; word = k; c = t[i] <= '9' ? 3 : keyword(t + i, k - i) ? 4 : 0; } } }
		} else if (c == 1 && ty == 2 && i > 2 && t[i - 1] == '/' && t[i - 2] == '*') c = 0;
		if (c != now && x >= left) ps(&"\033[0m\0 \033[36m\0\033[32m\0\033[33m\0\033[35m"[6 * (now = c)]);
		if (x >= left) { if (t[i] == '\t') { u32 k; for (k = 0; k < w && x + k < left + cols; k++) pc(' '); } else pc((u8)t[i] < 32 || t[i] == 127 ? '?' : t[i]); }
		x += w;
	}
	if (now) ps("\033[0m"); if (x < left + cols) ps("\033[K");
}
static void hint(const char *s)		/* "^X Exit|^O Write Out|.." with the keys highlighted */
{
	u32 w = cols / 5, k, x;
	for (x = 0; *s && x + w <= cols; x += w) {
		ps("\033[7m"); for (k = 0; *s && *s != ' '; k++) pc(*s++);
		ps("\033[0m"); for (; *s && *s != '|'; k++) if (k < w) pc(*s++); else s++;
		if (*s) s++;
		if (x + 2 * w <= cols) for (; k < w; k++) pc(' ');
	}
	ps("\033[K");
}
static void draw(void)
{
	u32 r, i, y = 0, x = col(cur), l;
	l = x < cols - 1 ? 0 : (x - cols / 2) / 8 * 8; if (l != left) left = l, full = 1;
	if (cur < top) top = begin(cur), full = 1;
	for (i = top; ; y++) { u32 e = end(i); if (cur <= e || e >= n) break; i = e + 1; }
	for (; y >= nr; y--) top = down(top), full = 1;
	ps("\033[?25l");
	if (full) {
		if (!vi) { const char *m = dirty ? "Modified " : ""; u32 a = strlen(path), k; pf("\033[1;1H\033[7m  %s", me); for (k = 2 + strlen(me); k < (cols > a ? (cols - a) / 2 : 1) || k < 12; k++) pc(' '); ps(path); for (k += a; k + strlen(m) < cols; k++) pc(' '); if (k + strlen(m) <= cols) ps(m); ps("\033[0m"); }
		for (i = top, r = 0; r < nr; r++) { if (i <= n && (r == 0 || i) && !(i == n && r && n && t[n - 1] == '\n')) { draw_line(r, i); i = end(i); i = i < n ? i + 1 : n + 1; } else pf("\033[%u;1H%s\033[K", r + r0 + 1, vi ? "\033[34m~\033[0m" : ""); }
		if (!vi && rows > nr + 2u) {
			pf("\033[%u;1H", rows - 1); hint("^G Help|^O Write Out|^W Where Is|^K Cut|^C Location");
			pf("\033[%u;1H", rows); hint("^X Exit|^S Save|^U Paste|^_ Go To Line|M-U Undo");
		}
	}
	else draw_line(y, begin(cur));
	full = 0;
	r = vi ? rows : rows > nr + 2u ? rows - 2 : rows;
	pf("\033[%u;1H", r);
	if (note) { if (vi) ps(note); else { for (l = strlen(note) + 4; l < cols; l += 2) pc(' '); pf("\033[7m[ %s ]\033[0m", note); } }
	else if (vi && ins) ps("\033[1m-- INSERT --\033[0m");
	ps("\033[K");
	if (vi && cols > 40) pf("\033[%u;%uH%u,%u", rows, cols - 14, lineno(cur), x + 1);
	pf("\033[%u;%uH\033[?25h", y + r0 + 1, x - left + 1);
	note = NULL; flush();
}
static void keep(void)			/* remembers the text, for undo */
{
	changed = 1;
	if (oldroom < n + 1) { if (old) sys(NR_munmap, old, oldroom); oldroom = (n + 4096) & ~4095u; old = (char *)sys(NR_mmap2, 0, oldroom, 3, 0x22, -1, 0); if (BADPTR(old)) { old = NULL; oldroom = 0; return; } }
	memcpy(old, t, n); oldn = n; oldcur = cur;
}
static void undo(void)
{
	u32 k, m = n, c = cur; if (!old) { note = "Nothing to undo"; return; }
	if (oldn > room || n > oldroom) return;
	for (k = 0; k < n || k < oldn; k++) { char x = k < n ? t[k] : 0; if (k < oldn) t[k] = old[k]; if (k < n) old[k] = x; }
	n = oldn; oldn = m; cur = oldcur; oldcur = c; dirty = full = 1; note = "Undid the last change";
}
static int insert(const char *s, u32 k)
{
	if (n + k > room) {
		long b = sys(NR_mmap2, 0, room * 2, 3, 0x22, -1, 0);
		if (BADPTR(b)) { note = "Out of memory"; return -1; }
		memcpy((char *)b, t, n); sys(NR_munmap, t, room); t = (char *)b; room *= 2;
	}
	memmove(t + cur + k, t + cur, n - cur); memcpy(t + cur, s, k); n += k; cur += k; if (!dirty) dirty = full = 1;
	return 0;
}
static void cut(u32 a, u32 b) { if (b > n) b = n; memmove(t + a, t + b, n - b); n -= b - a; cur = a; if (!dirty) dirty = full = 1; }
static void yank(u32 a, u32 b, int more) { if (!more) nclip = 0; if (b > n) b = n; if (nclip + b - a <= 4096) memcpy(clip + nclip, t + a, b - a), nclip += b - a; else note = "Too much to keep"; }
static int ask(const char *q, char *b, u32 max)	/* b may hold a first answer; -1 when given up */
{
	u32 k = strlen(b); int c;
	for (;;) {
		b[k] = 0; pf("\033[%u;1H%s%s%s\033[0m\033[K", vi || rows <= nr + 2u ? rows : rows - 2, vi ? "" : "\033[7m", q, b); flush();
		c = key(); if (c == '\r' || c == '\n') return k; if (c < 0 || c == 27 || c == 3 || (vi && !k && (c == 8 || c == 127))) return -1;
		if ((c == 8 || c == 127) && k) { do k--; while (k && (b[k] & 0xc0) == 0x80); } else if (c >= 32 && c < 256 && c != 127 && k < max - 1) b[k++] = c;
	}
}
static int save(const char *to)	/* a new file takes the old one's place, so a power cut cannot lose both */
{
	char tmp[128]; struct stat64 st; u32 l = strlen(to), k, mode = 0644; long r = 0; int fd;
	if (l > 120) return note = "The name is too long", -1;
	memcpy(tmp, to, l); memcpy(tmp + l, ".new", 5);
	if (sys(NR_stat64, to, &st) >= 0) mode = st.mode & 0777;
	if ((fd = sys(NR_open, tmp, 01101, mode)) < 0) return note = fd == -30 ? "Cannot write here: this part of the system is read-only" : "Cannot write here", -1;
	for (k = 0; k < n && (r = sys(NR_write, fd, t + k, n - k)) > 0; k += r) ;
	if (r >= 0 && n && t[n - 1] != '\n') r = sys(NR_write, fd, "\n", 1) == 1 ? 1 : -1;	/* the last line ends with a newline, as with nano elsewhere */
	sys(NR_close, fd);
	if (r >= 0) r = sys(NR_rename, tmp, to); else sys(NR_unlink, tmp);
	if (r < 0) return note = "No space left, nothing was saved", -1;
	{ u32 x = lineno(n) - (!n || t[n - 1] == '\n'), i = 32; const char *s = x == 1 ? " line" : " lines"; msg[--i] = 0; k = strlen(s); while (k) msg[--i] = s[--k]; do msg[--i] = '0' + x % 10; while (x /= 10); s = "Wrote "; k = 6; while (k) msg[--i] = s[--k]; note = msg + i; }
	dirty = 0; full = 1; return 0;
}
static int seek(int back)		/* the next place where `find` occurs */
{
	u32 r = strlen(find), i, p; if (!r) return 0;
	for (i = 1; i <= n; i++) { p = back ? (cur + n + 1 - i) % (n + 1) : (cur + i) % (n + 1); if (p + r <= n && !strncmp(t + p, find, r)) { if (back ? p > cur : p < cur) note = "Search wrapped"; cur = p; full = 1; return 1; } }
	note = "Not found"; return 0;
}
static int move(int k)			/* keys that only move; 1 when it was one */
{
	u32 i, step = k >= 256 + 'U' ? nr - 1 : 1; int back = k == 256 + 'A' || k == 256 + 'U';
	if (k == 256 + 'C') cur = next(cur);
	else if (k == 256 + 'D') cur = prev(cur);
	else if (k == 256 + 'H') cur = begin(cur);
	else if (k == 256 + 'F') cur = end(cur);
	else if (back || k == 256 + 'B' || k == 256 + 'V') {
		for (; step--; ) { i = back ? up(cur) : down(cur); if (back ? begin(cur) == 0 : i == begin(cur)) break; cur = at(i, want); }
		return 2;
	}
	else return 0;
	return 1;
}
static void type(int k)			/* a character, with the rest of its UTF-8 bytes */
{ char ch = k; int more = k >= 0xf0 ? 3 : k >= 0xe0 ? 2 : k >= 0xc0; insert(&ch, 1); while (more-- && (k = key()) >= 0) { ch = k; insert(&ch, 1); } }
/* .lyne and .py files are made of blocks: a new line begins under the last one, Tab and Backspace go in steps of
 * four. Not while more keys are waiting: pasted text has its own blanks. */
static int stepped(void) { u32 l = strlen(path); struct { int fd; short want, got; } p = { 0, 1, 0 }; if (!((l > 5 && !strcmp(path + l - 5, ".lyne")) || (l > 3 && !strcmp(path + l - 3, ".py")))) return 0; return play || sys(NR_poll, &p, 1, 0) == 0; }
static void enter(void) { u32 a = begin(cur), k = 0; int s = stepped(), more = s && cur > a && t[cur - 1] == ':'; while (a + k < cur && t[a + k] == ' ') k++; insert("\n", 1); if (s) { if (more) k += 4; while (k--) insert(" ", 1); } full = 1; }
static void tab(void) { u32 k; if (!stepped()) { type('\t'); return; } for (k = 4 - (cur - begin(cur)) % 4; k--; ) insert(" ", 1); }
static void rub(int fwd);
static void back(void) { u32 a = begin(cur), k = cur - a, i; for (i = a; i < cur && t[i] == ' '; i++) ; if (k && i == cur && stepped()) { k = (k - 1) % 4 + 1; cut(cur - k, cur); } else rub(0); }
static void rub(int fwd) { u32 a = fwd ? cur : prev(cur), b = fwd ? next(cur) : cur, i; if (a == b) return; for (i = a; i < b; i++) if (t[i] == '\n') full = 1; cut(a, b); }
static const char keyhelp[] = "nano: arrows move, ^O or ^S saves, ^X leaves, ^K cuts lines, ^U pastes, ^W searches, M-U undoes";

static int nano_key(int k)		/* 1 to leave */
{
	static u32 where; static u8 typing; char b[80]; int r;
	if (k != 11) where = ~0u;
	if (!(typing && ((k >= 32 && k < 256) || k == '\r'))) { typing = 0; }
	if (k == 24) {	/* ^X */
		if (dirty) {
			for (;;) { b[0] = 0; pf("\033[%u;1H\033[7mSave modified buffer? (Y/N, ^C cancels) \033[0m\033[K", rows > nr + 2u ? rows - 2 : rows); flush(); r = key(); if (r < 0 || (r | 32) == 'n') return 1; if (r == 3 || r == 27) { full = 1; return 0; } if ((r | 32) == 'y') break; }
			goto write;
		}
		return 1;
	}
	if (k == 15) {	/* ^O */
	write:	memcpy(b, path, strlen(path) + 1); full = 1; r = ask("File Name to Write: ", b, 80);
		if (r <= 0) { note = "Cancelled"; return 0; }
		if (!save(b)) { if (strcmp(b, path)) memcpy(path, b, r + 1); return k == 24; }
		return 0;
	}
	if (k == 19) { save(path); return 0; }
	if (k == 7) { note = keyhelp; return 0; }
	if (k == 3) { char *const m = msg; u32 x = lineno(cur), i = 23; m[i] = 0; do m[--i] = '0' + x % 10; while (x /= 10); memcpy(m + i - 5, "line ", 5); note = m + i - 5; return 0; }
	if (k == 23 || k == 6) { b[0] = 0; full = 1; r = ask(find[0] ? "Search (Enter repeats): " : "Search: ", b, 40); if (r < 0) return 0; if (r) memcpy(find, b, r + 1); seek(0); return 0; }
	if (k == 512 + 'w') { seek(0); return 0; }
	if (k == 31 || k == 512 + 'g') { b[0] = 0; full = 1; if (ask("Enter line number: ", b, 10) > 0) cur = linepos(num(b, NULL)); return 0; }
	if (k == 11) {	/* ^K, repeated: collects lines */
		u32 a = begin(cur), e = end(cur); if (e < n) e++; if (e == a) return 0;
		if (where != a) keep();
		yank(a, e, where == a); cut(a, e); where = a; full = 1; return 0;
	}
	if (k == 21) { keep(); if (nclip) insert(clip, nclip); full = 1; return 0; }
	if (k == 512 + 'u') { undo(); return 0; }
	if (k == 1) cur = begin(cur);
	else if (k == 5) cur = end(cur);
	else if (k == 12) full = 1;
	else if (k == 25 || k == 22) return move(256 + (k == 25 ? 'U' : 'V')), 0;
	else if (k == 512 + '\\' || k == 512 + '|') cur = 0; else if (k == 512 + '/') cur = n;
	else if (k == 127 || k == 8 || k == 256 + 'X' || k == 4) { keep(); if (k == 4 || k == 256 + 'X') rub(1); else back(); }
	else if (k == '\r' || k == '\n') { if (!typing) keep(); typing = 1; enter(); }
	else if (k == '\t' || (k >= 32 && k < 256)) { if (!typing) keep(); typing = 1; if (k == '\t') tab(); else type(k); }
	return 0;
}
/* ---- vi ---- */
static int kind(u32 i) { char c = i < n ? t[i] : ' '; return c <= ' ' ? 0 : (c | 32) >= 'a' && (c | 32) <= 'z' ? 1 : (c >= '0' && c <= '9') || c == '_' || c & 0x80 ? 1 : 2; }
static int vi_move(int k, u32 cnt, int given)	/* 1: moved, 2: whole lines, 0: not a move */
{
	u32 c0 = cnt;
	if (k == 'G') { cur = given ? linepos(cnt) : begin(n && t[n - 1] == '\n' ? n - 1 : n); return 2; }
	if (k == 'g') { if (key() != 'g') return 1; cur = given ? linepos(cnt) : 0; return 2; }
	if (k == 4 || k == 21) { for (cnt = nr / 2; cnt--; ) move(256 + (k == 4 ? 'B' : 'A')); return 3; }
	if (k == 6 || k == 2) return move(256 + (k == 6 ? 'V' : 'U')), 3;
	for (; cnt--; ) switch (k) {
	case 'h': case 8: case 127: case 256 + 'D': if (cur > begin(cur)) cur = prev(cur); break;
	case 'l': case ' ': case 256 + 'C': if (cur < end(cur)) cur = next(cur); break;
	case 'j': case '\r': case '\n': case '+': case 256 + 'B': { u32 i = down(cur); if (i != begin(cur) && !(i == n && n && t[n - 1] == '\n')) cur = at(i, want); if (k == '\r' || k == '\n' || k == '+') cur = begin(cur); if (!cnt) return k == '\r' || k == '\n' || k == '+' ? 2 : 3; break; }
	case 'k': case '-': case 256 + 'A': if (begin(cur)) cur = at(up(cur), want); if (!cnt) return 3; break;
	case 'w': case 'W': { int d = kind(cur); while (cur < n && d && (k == 'W' ? kind(cur) : kind(cur) == d)) cur++; while (cur < n && !kind(cur)) cur++; break; }
	case 'e': cur = next(cur); while (cur < n && !kind(cur)) cur++; { int d = kind(cur); while (cur + 1 < n && kind(cur + 1) == d) cur++; } break;
	case 'b': case 'B': while (cur && !kind(cur - 1)) cur--; { int d = cur ? kind(cur - 1) : 0; while (cur && d && (k == 'B' ? kind(cur - 1) : kind(cur - 1) == d)) cur--; } break;
	case '0': case 256 + 'H': cur = begin(cur); break;
	case '^': for (cur = begin(cur); cur < n && (t[cur] == ' ' || t[cur] == '\t'); cur++) ; break;
	case '$': case 256 + 'F': cur = end(cur); break;
	case 'n': case 'N': seek(k == 'N'); break;
	case 256 + 'U': case 256 + 'V': move(k); return 3;
	default: return 0;
	}
	(void)c0; return 1;
}
static int vi_colon(void)		/* 1 to leave */
{
	char b[80] = "", *p = b; int w, q, r = ask(":", b, 80), force; full = 1;
	if (r <= 0) return 0;
	if (*p >= '0' && *p <= '9') { cur = linepos(num(p, NULL)); return 0; }
	if (*p == '$' && !p[1]) { vi_move('G', 1, 0); return 0; }
	if ((p[0] == '%' && p[1] == 's') || (p[0] == 's' && p[1] && p[1] != 'e')) {	/* :s/a/b/ and :%s/a/b/g, plain text */
		int all = *p == '%'; char d, *a, *z, *g; u32 la, lz, i, e, hits = 0; p += 1 + all; d = *p++; a = p; if (!d || !(z = strchr(a, d))) { note = "usage: :%s/old/new/g"; return 0; } *z++ = 0; g = strchr(z, d); if (g) *g++ = 0;
		la = strlen(a); lz = strlen(z); keep(); if (!la) return 0;
		for (i = all ? 0 : begin(cur), e = all ? n : end(cur); i + la <= e; ) { if (strncmp(t + i, a, la)) { i++; continue; } cut(i, i + la); if (insert(z, lz)) break; e = e - la + lz; i += lz; hits++; if (!g || !strchr(g, 'g')) i = end(i); }
		if (cur > n) cur = n; cur = begin(cur); if (!hits) note = "Pattern not found"; return 0;
	}
	if (!strncmp(p, "set", 3)) return 0;
	w = *p == 'w' || *p == 'x'; q = *p == 'q' || *p == 'x' || (w && p[1] == 'q'); force = strchr(p, '!') != NULL;
	if (!w && !q) { note = "Not a command here; :w :q :q! :wq :%s/old/new/g :12"; return 0; }
	if (w && !(*p == 'x' && !dirty)) { char *f = strchr(p, ' '); const char *to = f && f[1] ? f + 1 : path; if (!*to) { note = "No file name"; return 0; } if (save(to)) return 0; if (!*path) memcpy(path, to, strlen(to) + 1); }
	if (q && dirty && !force) { note = "No write since last change (add ! to override)"; return 0; }
	return q;
}
static int vi_key(int k)
{
	u32 cnt = 0, a, b; int given, m;
	if (ins) {
		if (k == 27 || k == 3) { ins = 0; if (cur > begin(cur)) cur = prev(cur); }
		else if (k >= 256) return move(k) == 2 ? 2 : 0;
		else if (k == 8 || k == 127) back();
		else if (k == '\r' || k == '\n') enter();
		else if (k == 23) { a = cur; vi_move('b', 1, 0); cut(cur, a); full = 1; }
		else if (k == '\t') tab(); else if (k >= 32) type(k);
		return 0;
	}
	while (k >= '1' && k <= '9' ? 1 : k == '0' && cnt) cnt = cnt * 10 + k - '0', k = key();
	given = cnt != 0; if (!given) cnt = 1;
	if (cnt > 9999) cnt = 9999;
	if ((m = vi_move(k, cnt, given))) { if (m == 1 || m == 2) return 0; return 2; }
	switch (k) {
	case ':': return vi_colon();
	case '/': case '?': { char s[40] = ""; int r = ask(k == '/' ? "/" : "?", s, 40); full = 1; if (r > 0) memcpy(find, s, r + 1); if (r >= 0) seek(k == '?'); return 0; }
	case 'Z': if (key() == 'Z') return !dirty || !save(path); return 0;
	case 12: full = 1; return 0;
	case 'u': undo(); changed = 0; return 0;
	case 'i': case 256 + '2': keep(); ins = 1; return 0;
	case 'a': keep(); if (cur < end(cur)) cur = next(cur); ins = 1; return 0;
	case 'I': keep(); vi_move('^', 1, 0); ins = 1; return 0;
	case 'A': keep(); cur = end(cur); ins = 1; return 0;
	case 'o': keep(); cur = end(cur); insert("\n", 1); full = ins = 1; return 0;
	case 'O': keep(); cur = begin(cur); insert("\n", 1); cur--; full = ins = 1; return 0;
	case 'x': case 256 + 'X': case 's': keep(); a = cur; while (cnt-- && cur < end(cur)) cur = next(cur); yank(a, cur, 0); cut(a, cur); if (k == 's') ins = 1; return 0;
	case 'X': keep(); if (cur > begin(cur)) rub(0); return 0;
	case 'r': m = key(); if (m >= 32 && m < 256 && cur < end(cur)) { keep(); rub(1); type(m); cur = prev(cur); } return 0;
	case '~': if (kind(cur) == 1 && (t[cur] | 32) >= 'a') { keep(); t[cur] ^= 32; dirty = 1; } cur = cur < end(cur) ? next(cur) : cur; return 0;
	case 'J': a = end(cur); if (a < n) { keep(); t[a] = ' '; while (a + 1 < n && (t[a + 1] == ' ' || t[a + 1] == '\t')) cut(a + 1, a + 2); cur = a; dirty = full = 1; } return 0;
	case 'D': case 'C': keep(); yank(cur, end(cur), 0); cut(cur, end(cur)); if (k == 'C') ins = 1; return 0;
	case 'p': case 'P': if (!nclip) return 0; keep(); if (clip[nclip - 1] == '\n') { if (k == 'p') { cur = end(cur); if (cur < n) cur++; else insert("\n", 1); } else cur = begin(cur); a = cur; while (cnt--) insert(clip, nclip); cur = a; } else { if (k == 'p' && cur < end(cur)) cur = next(cur); while (cnt--) insert(clip, nclip); cur = prev(cur); } full = 1; return 0;
	case '.': play = nlast; redo = 1; return 0;
	case 'S': k = 'c'; m = 'c'; a = begin(cur); goto lines;
	case 'Y': a = begin(cur); goto lines;
	case 'd': case 'y': case 'c':
		m = key(); { u32 c2 = 0; while (m >= '1' && m <= '9' ? 1 : m == '0' && c2) c2 = c2 * 10 + m - '0', m = key(); if (c2) cnt *= c2, given = 1; }
		a = cur;
		if (m == k) {
			a = begin(cur);
	lines:		for (b = a; cnt-- && b < n; ) { b = end(b); if (b < n) b++; }
			yank(a, b, 0); if (nclip && clip[nclip - 1] != '\n' && nclip < 4096) clip[nclip++] = '\n';
			if (k == 'd') { keep(); if (b == n && a && t[n - 1] != '\n') a--; cut(a, b); cur = begin(cur < n ? cur : n && t[n - 1] == '\n' ? n - 1 : n); }
			else if (k == 'c') { keep(); if (b > a && t[b - 1] == '\n') b--; cut(a, b); ins = 1; }
			full = 1; return 0;
		}
		if (k == 'c' && m == 'w') m = 'e';
		{ int w = vi_move(m, cnt, given); if (!w) return 0; if (w == 2 || w == 3) { b = cur; if (b < a) { u32 x = a; a = b; b = x; } a = begin(a); b = end(b); if (b < n) b++; } else { b = cur; if (m == 'e') b = next(b); if (m == 'w' && b > end(a)) b = end(a); if (b < a) { u32 x = a; a = b; b = x; } } }
		yank(a, b, 0); cur = a; if (k != 'y') { keep(); cut(a, b); if (k == 'c') ins = 1; } full = 1; return 0;
	}
	return 0;
}
int edit_main(int c, char **v)
{
	struct termios was, raw; struct stat64 st; int fd, k; long r; u32 line = 0; char name[128];
	vi = me[0] == 'v';
	for (; c > 1 && (v[1][0] == '+' || (v[1][0] == '-' && v[1][1])); c--, v++) if (v[1][0] == '+') line = v[1][1] ? num(v[1] + 1, NULL) : ~0u;
	if (!term(0, &was)) return fail("standard input", 25);
	path = name; name[0] = 0; if (c > 1) { if (strlen(v[1]) > 119) return fail(v[1], 36); memcpy(name, v[1], strlen(v[1]) + 1); }
	room = 4096; fd = name[0] ? sys(NR_open, path, 0, 0) : -2;
	if (fd >= 0) { sys(NR_stat64, path, &st); if (ISDIR(st.mode)) return fail(path, 21); while (room < (u32)st.size + 1024) room += 4096; }
	else if (fd != -2) return fail(path, fd);
	else note = vi && name[0] ? "[New File]" : "New File";
	r = sys(NR_mmap2, 0, room, 3, 0x22, -1, 0); if (BADPTR(r)) return fail(path, r);
	t = (char *)r; r = sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0); if (BADPTR(r)) return fail(path, r); clip = (char *)r;
	if (fd >= 0) { while (n < room && (r = sys(NR_read, fd, t + n, room - n)) > 0) n += r; sys(NR_close, fd); }
	raw = was; raw.i = 0; raw.l = 0; raw.cc[6] = 1; raw.cc[5] = 0; sys(NR_ioctl, 0, 0x5402, &raw); resized();
	if (line) cur = line == ~0u ? n : linepos(line);
	ps("\033[?1049h");		/* the other screen: what was there comes back at the end */
	for (full = 1; ; ) {
		draw(); if ((k = key()) == -2) { ps("\033[2J"); continue; }
		if (k < 0) break;
		if (!vi) { int m = k >= 256 && k < 512 && k != 256 + 'X' ? move(k) : 0; if (m == 2) continue; if (!m && nano_key(k)) break; if (k == 25 || k == 22) continue; }
		else {
			int m; if (!ins && !redo) nrec = 1, rec[0] = k, changed = 0;
			m = vi_key(k); if (m == 1) break;
			if (!ins && !play) { if (changed && !redo && nrec < REC) nlast = nrec, memcpy(last, rec, 2 * nrec); redo = 0; } if (m == 2) continue; if (!ins && cur && cur == end(cur) && cur > begin(cur)) { u32 w = col(cur); cur = prev(cur); want = k == '$' ? 9999 : w; if (k == '$') continue; } }
		want = col(cur);
	}
	ps("\033[H\033[2J\033[?1049l"); flush(); sys(NR_ioctl, 0, 0x5402, &was); return 0;
}
