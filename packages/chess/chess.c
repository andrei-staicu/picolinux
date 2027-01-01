/* chess: against the board.
 *   chess [LEVEL] [black]       1 to 6, how long it thinks: 1 a moment, 3 two seconds, 6 half a minute
 *   chess perft DEPTH [FEN]     counts all positions that can be reached, to compare with the numbers that are known
 *   chess play MS MOVES [FEN]   plays against itself and prints the moves
 * Arrows and Enter move a piece, u takes back, t turns the board, n begins again, q leaves. */
#include <poll.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pico.h>

typedef unsigned int u32;
typedef struct { unsigned char from, to, kind, take; } move; /* kind: 1 two steps, 2 in passing, 3 castling, 4 to 7 becomes N B R Q */
enum { P = 1, N, B, R, Q, K, BLACK = 8 };
#define DEEP 32

static signed char b[128];	/* a8 is 0, h8 is 7, a1 is 112; 1 to 6 white, 9 to 14 black */
static unsigned char king[2], castle, ep; static int side, quiet_moves;
static struct { unsigned char castle, ep, quiet; } old[300]; static int ply;	/* what a move cannot bring back */
static move list[DEEP * 64], played[300]; static u32 seen[300]; static move pv, best_; static u32 until, nodes; static int over_;
static move killer[DEEP];
static const signed char steps[] = { -33, -31, -18, -14, 14, 18, 31, 33, -17, -15, 15, 17, -16, -1, 1, 16 };
static const short worth[] = { 0, 100, 320, 330, 500, 900, 0 };
static const signed char rank_[7][8] = { { 0 }, { 0, 60, 28, 14, 8, 2, 0, 0 }, { -30, -5, 12, 18, 16, 10, -8, -30 }, { -12, 2, 8, 10, 10, 8, 4, -12 }, { 4, 18, 0, 0, 0, 0, 0, 4 }, { -4, 0, 4, 5, 5, 3, 0, -6 }, { -50, -45, -40, -35, -28, -20, 4, 20 } };	/* from the other side to one's own */
static const signed char file_[7][8] = { { 0 }, { -4, 0, 2, 12, 12, 0, 0, -4 }, { -26, -8, 6, 12, 12, 6, -8, -26 }, { -8, 4, 4, 6, 6, 4, 4, -8 }, { 0, 0, 4, 8, 8, 4, 0, 0 }, { -4, 0, 2, 4, 4, 2, 0, -4 }, { 16, 18, 6, -6, 0, -4, 20, 14 } };

static int attacked(int s, int by)	/* does BY (0 white, 1 black) reach the field? */
{
	int i, t, c = by * BLACK, d = by ? -1 : 1;
	for (i = 15; i <= 17; i += 2) { t = s + d * i; if (!(t & 0x88) && b[t] == P + c) return 1; }
	for (i = 0; i < 8; i++) { t = s + steps[i]; if (!(t & 0x88) && b[t] == N + c) return 1; }
	for (i = 8; i < 16; i++) {
		int st = steps[i], p, n = 0;
		for (t = s + st; !(t & 0x88); t += st) { n++; if (!(p = b[t])) continue; if (p == Q + c || p == (i < 12 ? B : R) + c || (n == 1 && p == K + c)) return 1; break; }
	}
	return 0;
}
static move *add(move *m, int f, int t, int kind) { m->from = f; m->to = t; m->kind = kind; m->take = kind == 2 ? P + (side ? 0 : BLACK) : b[t]; return m + 1; }
static move *pawn(move *m, int f, int t) { int k; if ((t >> 4) % 7) return add(m, f, t, 0); for (k = 7; k >= 4; k--) m = add(m, f, t, k); return m; }
static move *moves(move *m, int takes)	/* all that the pieces could do; whether the king stands in check afterwards is seen later */
{
	int s, i, c = side * BLACK, t, d = side ? 16 : -16;
	for (s = 0; s < 120; s = (s + 9) & ~8) {
		int p = b[s] - c, from, to, far; if (p < 1 || p > 6) continue;
		if (p == P) {
			if (!b[s + d] && (!takes || ((s + d) >> 4) % 7 == 0)) { m = pawn(m, s, s + d); if (s >> 4 == (side ? 1 : 6) && !b[s + 2 * d]) m = add(m, s, s + 2 * d, 1); }
			for (i = -1; i <= 1; i += 2) { t = s + d + i; if (t & 0x88) continue; if (b[t] && (b[t] >> 3) != side) m = pawn(m, s, t); else if (t == ep && ep) m = add(m, s, t, 2); }
			continue;
		}
		from = p == N ? 0 : p == R ? 12 : 8; to = p == N ? 8 : p == B ? 12 : 16; far = p != N && p != K;
		for (i = from; i < to; i++) for (t = s + steps[i]; !(t & 0x88); t += steps[i]) { if (b[t]) { if ((b[t] >> 3) != side) m = add(m, s, t, 0); break; } if (!takes) m = add(m, s, t, 0); if (!far) break; }
		if (p == K && !takes && s == (side ? 4 : 116) && !attacked(s, !side)) {
			if (castle & 1 << side * 2 && !b[s + 1] && !b[s + 2] && !attacked(s + 1, !side)) m = add(m, s, s + 2, 3);
			if (castle & 2 << side * 2 && !b[s - 1] && !b[s - 2] && !b[s - 3] && !attacked(s - 1, !side)) m = add(m, s, s - 2, 3);
		}
	}
	return m;
}
static int lost(int s) { return s == 116 ? 3 : s == 4 ? 12 : s == 119 ? 1 : s == 112 ? 2 : s == 7 ? 4 : s == 0 ? 8 : 0; }	/* who moves from here, or is taken here, castles no more */
static void undo(move m)
{
	int p; side = !side; ply--; castle = old[ply].castle; ep = old[ply].ep; quiet_moves = old[ply].quiet; p = b[m.to]; if (m.kind > 3) p = P + side * BLACK;
	b[m.from] = p; b[m.to] = m.kind == 2 ? 0 : m.take; if ((p & 7) == K) king[side] = m.from;
	if (m.kind == 2) b[m.to + (side ? -16 : 16)] = m.take;
	if (m.kind == 3) { int r = m.to > m.from; b[r ? m.to + 1 : m.to - 2] = b[r ? m.to - 1 : m.to + 1]; b[r ? m.to - 1 : m.to + 1] = 0; }
}
static int make(move m)	/* 0: it was not allowed, and nothing has changed */
{
	int p = b[m.from]; old[ply].castle = castle; old[ply].ep = ep; old[ply].quiet = quiet_moves; ply++; quiet_moves = m.take || (p & 7) == P ? 0 : quiet_moves + 1;
	castle &= ~(lost(m.from) | lost(m.to)); ep = m.kind == 1 ? (m.from + m.to) / 2 : 0; b[m.to] = m.kind > 3 ? m.kind - 2 + side * BLACK : p; b[m.from] = 0;
	if (m.kind == 2) b[m.to + (side ? -16 : 16)] = 0;
	if (m.kind == 3) { int r = m.to > m.from; b[r ? m.to - 1 : m.to + 1] = b[r ? m.to + 1 : m.to - 2]; b[r ? m.to + 1 : m.to - 2] = 0; }
	if ((p & 7) == K) king[side] = m.to; side = !side; if (!attacked(king[!side], side)) return 1;
	undo(m); return 0;
}
static u32 perft(int d, move *l) { move *e = moves(l, 0), *m; u32 n = 0; for (m = l; m < e; m++) if (make(*m)) { n += d > 1 ? perft(d - 1, e) : 1; undo(*m); } return n; }

static int value(void)	/* for the side that moves, in hundredths of a pawn */
{
	int s, v = 0, big = 0, kings = 0; static unsigned char pawns[2][10]; memset(pawns, 0, sizeof pawns);
	for (s = 0; s < 120; s = (s + 9) & ~8) { int p = b[s]; if (p && (p & 7) != P && (p & 7) != K) big += worth[p & 7]; if ((p & 7) == P) pawns[p >> 3][(s & 7) + 1]++; }
	for (s = 0; s < 120; s = (s + 9) & ~8) {
		int p = b[s], k = p & 7, c = p >> 3, r, f = s & 7, w; if (!p) continue; r = c ? 7 - (s >> 4) : s >> 4;
		if (k == K && big < 2600) w = 24 - 8 * (abs(2 * f - 7) / 2 + abs(2 * r - 7) / 2); else w = worth[k] + rank_[k][r] + file_[k][f];
		if (k == P) { if (pawns[c][f + 1] > 1) w -= 8; if (!pawns[c][f] && !pawns[c][f + 2]) w -= 10; if (!pawns[!c][f] && !pawns[!c][f + 1] && !pawns[!c][f + 2]) w += (6 - r) * (6 - r) * 4; }
		if (k == R && !pawns[c][f + 1]) w += pawns[!c][f + 1] ? 8 : 16; v += c ? -w : w;
	}
	if (big < 1400) { int win = v > 0 ? 0 : 1; kings = abs((king[0] & 7) - (king[1] & 7)) + abs((king[0] >> 4) - (king[1] >> 4)); if (v > 250 || v < -250) v += win ? kings * 3 : -kings * 3; }	/* the stronger king comes closer */
	return side ? -v : v;
}
static u32 position(void) { u32 h = side * 77 + castle * 5 + ep; int s; for (s = 0; s < 120; s = (s + 9) & ~8) h = (h ^ b[s]) * 16777619u + (h >> 15); return h; }
static int late(void) { if (!(++nodes & 255) && (int)(millis() - until) >= 0) over_ = 1; return over_; }
static int weight(move *m, int d) { if (m->take) return 1000 + worth[m->take & 7] * 8 - worth[b[m->from] & 7] / 8 + (m->kind > 3) * 99; if (m->kind == 7) return 900; if (killer[d].from == m->from && killer[d].to == m->to) return 800; return file_[b[m->from] & 7][m->to & 7] - file_[b[m->from] & 7][m->from & 7]; }
static void pick(move *m, move *e, int d) { move *x, *w = m, t; int a = -99999, v; for (x = m; x < e; x++) if ((v = weight(x, d)) > a) a = v, w = x; t = *m; *m = *w; *w = t; }	/* the one that promises most goes first */
static int calm(int al, int be, move *l, int d)	/* only takes, until nothing hangs */
{
	int v = value(); move *e, *m; if (late()) return 0; if (v >= be || d >= DEEP - 1 || l > list + DEEP * 64 - 250) return v; if (v > al) al = v; e = moves(l, 1);
	for (m = l; m < e; m++) { pick(m, e, d); if (v + worth[m->take & 7] + (m->kind > 3 ? 800 : 0) + 150 < al) continue; if (!make(*m)) continue; { int x = -calm(-be, -al, e, d + 1); undo(*m); if (over_) return 0; if (x >= be) return x; if (x > al) al = x; } }
	return al;
}
static int search(int depth, int al, int be, move *l, int d)
{
	move *e, *m; int any = 0, check = attacked(king[side], !side); if (late()) return 0; if (d && quiet_moves >= 100) return 0; if (check) depth++; if (depth <= 0 || d >= DEEP - 2 || l > list + DEEP * 64 - 300) return calm(al, be, l, d);
	if (d == 1) { u32 h = position(); int i, n = 0; for (i = ply - quiet_moves < 0 ? 0 : ply - quiet_moves; i < ply; i++) n += seen[i] == h; if (n) return 0; }
	e = moves(l, 0);
	if (!d) for (m = l; m < e; m++) if (!memcmp(m, &pv, 3)) { move t = *l; *l = *m; *m = t; break; }
	for (m = l; m < e; m++) {
		int x; if (d || m > l) pick(m, e, d); if (!make(*m)) continue;
		if (!any) x = -search(depth - 1, -be, -al, e, d + 1); else { int less = depth > 2 && any > 4 && !m->take && !check && m->kind < 4; x = -search(depth - 1 - less, -al - 1, -al, e, d + 1); if (!over_ && x > al && (less || x < be)) x = -search(depth - 1, -be, -al, e, d + 1); }
		undo(*m); if (over_) return 0; any++;
		if (x > al) { al = x; if (!d) best_ = *m; if (x >= be) { if (!m->take) killer[d] = *m; return x; } }
	}
	return any ? al : check ? d - 20000 : 0;
}
static int legal(move *l) { move *e = moves(l, 0), *m, *o = l; for (m = l; m < e; m++) if (make(*m)) { undo(*m); *o++ = *m; } return o - l; }
static int think(int ms, int *depth)	/* the move is in pv */
{
	int d, v = 0, x; u32 from = millis(); until = from + ms; nodes = 0; over_ = 0; memset(killer, 0, sizeof killer); if (!legal(list)) return 0; pv = best_ = list[0]; *depth = 0; if (legal(list) == 1) return 0;
	for (d = 1; d < 20; d++) { x = search(d, -30000, 30000, list, 0); if (over_) break; pv = best_; v = x; *depth = d; if (x > 19000 || x < -19000 || (int)(millis() - from) > ms / 2) break; }
	return v;
}
static void setup(const char *f)
{
	static const char names[] = " PNBRQK  pnbrqk"; int s = 0; if (!f) f = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"; memset(b, 0, sizeof b); castle = ep = ply = quiet_moves = 0;
	for (; *f && *f != ' ' && s < 120; f++) if (*f == '/') s = (s & 0x70) + 16; else if (*f >= '1' && *f <= '8') s += *f - '0'; else { const char *p = strchr(names + 1, *f); if (p && !(s & 0x88)) { b[s] = p - names; if ((b[s] & 7) == K) king[b[s] >> 3] = s; s++; } }
	while (*f == ' ') f++; side = *f == 'b'; if (*f) f++; while (*f == ' ') f++; for (; *f && *f != ' '; f++) castle |= *f == 'K' ? 1 : *f == 'Q' ? 2 : *f == 'k' ? 4 : *f == 'q' ? 8 : 0;
	while (*f == ' ') f++; if (*f >= 'a' && *f <= 'h') ep = (8 - (f[1] - '0')) * 16 + *f - 'a'; while (*f && *f != ' ') f++; quiet_moves = atoi(f);
}
static const char *text(move m) { static char t[6]; t[0] = 'a' + (m.from & 7); t[1] = '8' - (m.from >> 4); t[2] = 'a' + (m.to & 7); t[3] = '8' - (m.to >> 4); t[4] = m.kind > 3 ? "nbrq"[m.kind - 4] : 0; t[5] = 0; return t; }
static int thin(void) { int s, n = 0; for (s = 0; s < 120; s = (s + 9) & ~8) { int k = b[s] & 7; if (k == P || k == R || k == Q) return 0; n += k == N || k == B; } return n < 2; }	/* nobody can win with that */
static const char *ended(void)	/* NULL: it goes on */
{
	int i, n = 0; u32 h = position(); if (!legal(list)) return attacked(king[side], !side) ? side ? "Mate. White wins" : "Mate. Black wins" : "Stalemate: a draw"; if (thin()) return "Nobody can win: a draw"; if (quiet_moves >= 100) return "50 quiet moves: a draw";
	for (i = 0; i < ply; i++) n += seen[i] == h; return n >= 2 ? "Three times the same: a draw" : NULL;
}
static int play(move m) { seen[ply] = position(); played[ply] = m; if (ply > 290) return 0; return make(m); }

static int cursor = 100, held = -1, turned, last_ = -1, last2 = -1; static const char *say; static char note[60];
/* Chess signs are in Unicode, but many fonts do not have them and show squares. So the pieces are pictures, 6 characters by 3, made only of
 * the five blocks that the fonts of Windows, macOS and Linux all have since the days of DOS: # full, ^ upper half, _ lower half, [ left, ] right.
 * They need a window of 80 x 24, or of 54 x 28. A window on the desktop is smaller and gets smaller ones, 5 by 2 (16 rows are enough).
 * Below that there are letters, and for who presses l. */
static const char art[][19] = { "                  ", "        __   ]##[ ", "  _#_  #^##   _##_", "  ][   ]##[  _##_ ", " #__#   ##   _##_ ", "[ ][ ]]####[ _##_ ", " _##_   ##   #### " };
static const char small[][11] = { "          ", "  _   ]#[ ", " _#_  ^## ", " ]#[  _#_ ", " #_#  ### ", "# # #^###^", " _#_  _#_ " };
static void block(int c) { fputs(c == '#' ? "\xe2\x96\x88" : c == '^' ? "\xe2\x96\x80" : c == '_' ? "\xe2\x96\x84" : c == '[' ? "\xe2\x96\x8c" : c == ']' ? "\xe2\x96\x90" : " ", stdout); }
static int letters_;
static int row_, left_, right_;	/* where the lines beside or below the board go */
static void line(const char *t, const char *how)	/* broken between words */
{
	int room = right_ - left_, x = 0; const char *e; printf("\033[%d;%dH\033[0m\033[K%s", ++row_, left_ + 1, how);
	while (*t) { for (e = t; *e == ' '; e++) ; while (*e && *e != ' ') e++; if (x && x + (e - t) > room) { while (*t == ' ') t++; printf("\033[%d;%dH\033[0m\033[K%s", ++row_, left_ + 1, how); x = 0; } for (; t < e; t++, x++) putchar(*t == '~' ? ' ' : *t); }	/* ~ is a blank where no line ends */
}
static void show(void)
{
	int i, j, n = legal(list), k, x, y, tall, wide, large, beside; static int was = -1; unsigned short z[4] = { 24, 80, 0, 0 }; ioctl(1, 0x5413, z); if (!z[0] || !z[1]) z[0] = 24, z[1] = 80;
	tall = letters_ ? 1 : (z[0] >= 24 && z[1] >= 76) || (z[0] >= 28 && z[1] >= 54) ? 3 : (z[0] >= 16 && z[1] >= 64) || (z[0] >= 21 && z[1] >= 46) ? 2 : 1;
	large = tall > 1; wide = tall == 3 ? 6 : tall == 2 ? 5 : 3; beside = large && z[1] >= 3 + 8 * wide + 20; k = z[0] * 1000 + z[1] + letters_ * 1000000; if (was != k) { printf("\033[0m\033[2J"); was = k; }
	for (i = 0; i < 8; i++) for (y = 0; y < tall; y++) {
		int r = turned ? 7 - i : i; printf("\033[%d;1H\033[0m", i * tall + y + 1 + !large); if (y == (tall - 1) / 2) printf(" \033[38;5;245m%d\033[0m ", 8 - r); else printf("   ");
		for (j = 0; j < 8; j++) {
			int s = r * 16 + (turned ? 7 - j : j), c = (r + s) & 1 ? 66 : 109, can = 0, p = b[s] & 7; if (held >= 0) for (k = 0; k < n; k++) can |= list[k].from == held && list[k].to == s;
			if (s == last_ || s == last2) c = 143; if (can && p) c = 172; if (s == held) c = 215; if (s == cursor) c = 204;
			printf("\033[48;5;%d;38;5;%dm", c, can && !p ? 222 : b[s] & BLACK ? 232 : 231);
			if (!large) { if (can && !p) printf(" \xc2\xb7 "); else printf("\033[1m %c \033[22m", " PNBRQK"[p]); continue; }
			for (x = 0; x < wide; x++) {
				if (!x && y == tall - 1 && i == 7 && !(tall == 2 && p == Q)) printf("\033[38;5;236m%c\033[38;5;%dm", 'a' + (s & 7), b[s] & BLACK ? 232 : 231);	/* no piece reaches into this corner */
				else if (can && !p) block(tall == 2 ? !y && x == 2 ? '_' : ' ' : y == 1 && (x == 2 || x == 3) ? '_' : ' '); else block(tall == 2 ? small[p][y * 5 + x] : art[p][y * 6 + x]);
			}
		}
	}
	if (!large) { printf("\033[10;1H\033[0m   \033[38;5;245m"); for (j = 0; j < 8; j++) printf(" %c ", turned ? 'h' - j : 'a' + j); }
	row_ = beside ? 1 : large ? 8 * tall : 11; left_ = beside ? 5 + 8 * wide : 1; right_ = z[1] - 1;
	line(say ? say : attacked(king[side], !side) ? "Check!" : side ? "Black moves" : "White moves", "\033[1m"); line(note, "\033[38;5;245m"); if (beside) line("", ""); line("arrows, Enter  u~back  t~turn  n~new  l~letters  q~leave", "\033[38;5;245m");
	if (!large && z[0] > 16) { line("", ""); line("P pawn  N knight  B bishop  R rook  Q queen  K king", "\033[38;5;245m"); line(letters_ ? "l shows pictures" : "a larger window shows pictures", "\033[38;5;245m"); }
	for (k = row_; beside && k < 12; ) line("", ""), k++; printf("\033[0m"); fflush(stdout);
}
static u32 tty_[15]; static void raw(int on) { u32 t[15]; if (!on) { ioctl(0, 0x5404, tty_); return; } if (ioctl(0, 0x5401, tty_)) return; memcpy(t, tty_, 60); t[0] &= ~0x500; t[3] &= ~11; ioctl(0, 0x5404, t); }	/* every key at once, without an echo */
static int key(void) { char c, e[2]; struct pollfd p = { 0, POLLIN, 0 }; if (read(0, &c, 1) != 1 || c == 3) return 'q'; if (c != 27) return c; if (poll(&p, 1, 40) <= 0) return 'q'; if (read(0, e, 1) != 1 || read(0, e + 1, 1) != 1) return 'q'; return e[1] == 'A' ? 'U' : e[1] == 'B' ? 'D' : e[1] == 'C' ? 'R' : e[1] == 'D' ? 'L' : 0; }
static void step(move m) { last_ = m.from; last2 = m.to; play(m); held = -1; say = ended(); }
static int becomes(void) { int c; say = "Which one?  q queen  r rook  b bishop  n knight"; show(); for (;;) { c = key(); if (c == 'q' || c == '\r') return 7; if (c == 'r') return 6; if (c == 'b') return 5; if (c == 'n') return 4; } }

int main(int argc, char **argv)
{
	static const int times[] = { 250, 800, 2000, 5000, 12000, 30000 }; int level = 2, man = 0, c, i, n, d, v;
	if (argc > 2 && !strcmp(argv[1], "perft")) { setup(argc > 3 ? argv[3] : NULL); v = millis(); printf("%u\n", perft(atoi(argv[2]), list)); return 0; }
	if (argc > 3 && !strcmp(argv[1], "play")) {
		int ms = atoi(argv[2]); n = atoi(argv[3]); setup(argc > 4 ? argv[4] : NULL);
		while (n-- && !(say = ended())) { u32 t = millis(); v = think(ms, &d); printf("%s %d %d %u %u\n", text(pv), v, d, nodes, millis() - t); play(pv); }
		if (say) printf("%s\n", say); return 0;
	}
	for (i = 1; i < argc; i++) if (!strcmp(argv[i], "black")) man = turned = 1; else if (argv[i][0] >= '1' && argv[i][0] <= '6') level = argv[i][0] - '0'; else { printf("usage: chess [1 to 6] [black]\n"); return 1; }
	setup(NULL); sprintf(note, "level %d", level); raw(1); printf("\033[?1049h\033[?25l\033[2J");
	for (;;) {
		if (!say && side != man) { say = "I think .."; show(); v = think(times[level - 1], &d); sprintf(note, "%s, %d moves deep, %u positions", text(pv), d, nodes); step(pv); }
		show(); c = key(); if (c == 'q') break;
		if (turned && strchr("UDLR", c)) c = c == 'U' ? 'D' : c == 'D' ? 'U' : c == 'L' ? 'R' : c == 'R' ? 'L' : c;
		if (c == 'U' && cursor > 15) cursor -= 16; if (c == 'D' && cursor < 112) cursor += 16; if (c == 'L' && cursor & 7) cursor--; if (c == 'R' && (cursor & 7) < 7) cursor++;
		if (c == 't') turned = !turned; if (c == 'l') letters_ = !letters_; if (c == 'n') { setup(NULL); say = NULL; held = last_ = last2 = -1; }
		if (c == 'u' && ply > 1) { undo(played[ply - 1]); if (side != man) undo(played[ply - 1]); say = NULL; held = last_ = last2 = -1; }
		if ((c == '\r' || c == '\n' || c == ' ') && !say) {
			n = legal(list); if (held >= 0) { for (i = 0; i < n; i++) if (list[i].from == held && list[i].to == cursor) { move m = list[i]; if (m.kind > 3) { m.kind = becomes(); say = NULL; } step(m); break; } if (i < n) continue; }
			held = b[cursor] && (b[cursor] >> 3) == man && held != cursor ? cursor : -1;
		}
	}
	printf("\033[?25h\033[?1049l"); fflush(stdout); raw(0); return 0;
}
