/* adventure: plays stories in which one types what to do: files *.z3 for the Z-machine, version 3, as the text adventures of the eighties.
 *   adventure                 the story that came along       adventure FILE.z3      any other
 *   -w WIDTH   another width  -m KB   how much of the story is kept in memory (72)  -p   plain: no line at the top, no waiting (also when it does not talk to a terminal)
 * save and restore, typed in the story, ask for a name; the files are in $HOME/.adventure. Ctrl-C ends it.
 * What the story can change is in memory, and as much of the rest as fits; the last pages are read from the file when they are needed. */
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pico.h>

typedef unsigned char u8; typedef unsigned short u16; typedef short s16; typedef unsigned int u32;
enum { PAGES = 12, PSIZE = 1024, DEEP = 1024 };
static u8 *mem, *cache; static int fd; static u32 size, here_, pc, dyn; static struct { int no; u32 used; } page[PAGES]; static u32 clock_; static int last = 0;
static u16 stack[DEEP + 16], *sp = stack, *fp = stack;	/* a frame: pc high, pc low, where the old frame is, result << 8 | locals, locals ..; fp points at the locals */
static u32 objects, globals, words, abbrev; static int width = 78, height, plain, lines, column, window; static char word[256]; static int wlen;
static struct { u32 at; u32 n; } into[8]; static int ninto, screen_ = 1; static const char *name; static int quit_;

static void leave(int r) { if (!plain) printf("\033[r\033[%d;1H\n", height); fflush(stdout); exit(r); }
static void flush_(void);
static void wrong(const char *m, u32 x) { flush_(); printf("\n[%s: %x, at %x]\n", m, x, pc); leave(1); }
static u32 b(u32 a)
{
	int i, n, k = 0; if (a < here_) return mem[a]; if (a >= size) { wrong("the story reads outside of itself", a); return 0; }
	n = a / PSIZE; if (page[last].no != n) { for (i = 0; i < PAGES && page[i].no != n; i++) if (page[i].used < page[k].used) k = i; if (i == PAGES) { i = k; page[i].no = n; lseek(fd, n * PSIZE, 0); if (read(fd, cache + i * PSIZE, PSIZE) < 0) wrong("the story cannot be read", a); } last = i; page[i].used = ++clock_; }
	return cache[last * PSIZE + a % PSIZE];
}
static u32 w(u32 a) { return b(a) << 8 | b(a + 1); }
static void sb(u32 a, int v) { if (a >= dyn) wrong("the story writes where it may not", a); mem[a] = v; }
static void sw(u32 a, int v) { sb(a, v >> 8); sb(a + 1, v); }

/* ---- what is printed ---- */
static void newline(void)
{
	putchar('\n'); column = 0; if (plain) return;
	if (++lines >= height - 2) { struct { int fd; short want, got; } p = { 0, 1, 0 }; u32 t[15], o[15]; char c; printf("\033[7m more \033[0m"); fflush(stdout); ioctl(0, 0x5401, o); memcpy(t, o, 60); t[3] &= ~10; ioctl(0, 0x5404, t); poll((struct pollfd *)&p, 1, -1); if (read(0, &c, 1) != 1) leave(0); ioctl(0, 0x5404, o); printf("\r\033[K"); lines = 0; }
}
static int wide(const char *s, int n) { int k = 0; while (n--) k += (*s++ & 0xc0) != 0x80; return k; }
static void flush_(void) { int k = wide(word, wlen); if (!wlen) return; if (column + k > width && column) newline(); fwrite(word, 1, wlen, stdout); column += k; wlen = 0; }
static void put(int c)	/* a character of the Z-machine */
{
	static const u16 extra[] = { 0xe4, 0xf6, 0xfc, 0xc4, 0xd6, 0xdc, 0xdf, 0xbb, 0xab, 0xeb, 0xef, 0xff, 0xcb, 0xcf, 0xe1, 0xe9, 0xed, 0xf3, 0xfa, 0xfd, 0xc1, 0xc9, 0xcd, 0xd3, 0xda, 0xdd, 0xe0, 0xe8, 0xec, 0xf2, 0xf9, 0xc0, 0xc8, 0xcc, 0xd2, 0xd9, 0xe2, 0xea, 0xee, 0xf4, 0xfb, 0xc2, 0xca, 0xce, 0xd4, 0xdb, 0xe5, 0xc5, 0xf8, 0xd8, 0xe3, 0xf1, 0xf5, 0xc3, 0xd1, 0xd5, 0xe6, 0xc6, 0xe7, 0xc7, 0xfe, 0xf0, 0xde, 0xd0, 0xa3, 0x153, 0x152, 0xa1, 0xbf };
	if (ninto) { int i = ninto - 1; if (c) sb(into[i].at + 2 + into[i].n++, c); return; } if (!screen_ || window) return;
	if (c == 13) { flush_(); newline(); return; } if (c == ' ') { flush_(); if (column >= width) return; putchar(' '); column++; return; } if (c < 32 || (c > 126 && (c < 155 || c > 223))) return;
	if (c > 126) { u32 x = extra[c - 155]; word[wlen++] = 0xc0 | x >> 6; word[wlen++] = 0x80 | (x & 63); } else word[wlen++] = c; if (wlen > 250) flush_();
	if (c == '-') flush_();
}
static void number(int n) { char t[8], *p = t; sprintf(t, "%d", n); while (*p) put(*p++); }
static u32 text(u32 a, int deep)	/* gives the address behind it */
{
	static const char alpha[3][27] = { "abcdefghijklmnopqrstuvwxyz", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", " \r0123456789.,!?_#'\"/\\-:()" }; int set = 0, ab = 0, big = -1, i; u32 v;
	do { v = w(a); a += 2; for (i = 10; i >= 0; i -= 5) { int c = v >> i & 31;
		if (ab) { if (!deep) text(w(abbrev + 2 * ((ab - 1) * 32 + c)) * 2, 1); ab = 0; continue; } if (big >= 1000) { put((big - 1000) << 5 | c); big = -1; continue; } if (big == -2) { big = 1000 + c; continue; }
		if (!c) put(' '); else if (c < 4) ab = c; else if (c < 6) { set = c - 3; continue; } else if (set == 2 && c == 6) big = -2; else put(alpha[set][c - 6]); set = 0; } } while (!(v & 0x8000));
	return a;
}
/* ---- variables and things ---- */
static void push(int v) { if (sp >= stack + DEEP) wrong("the story needs too much room for its calls", DEEP); *sp++ = v; }
static int pop(void) { if (sp <= fp + (fp > stack ? fp[-1] & 15 : 0)) wrong("the story takes more than there is", 0); return *--sp; }
static int get(int v) { if (!v) return pop(); if (v < 16) return fp[v - 1]; return w(globals + 2 * (v - 16)); }
static void set(int v, int x) { if (!v) push(x); else if (v < 16) fp[v - 1] = x; else sw(globals + 2 * (v - 16), x); }
static int peek_(int v) { int x = get(v); if (!v) sp++; return x; } static void poke_(int v, int x) { if (!v) peek_(0), sp[-1] = x; else set(v, x); }	/* variables that are named, not used: the stack keeps its height */
static u32 object(int o) { if (o < 1 || o > 255) wrong("there is no such thing", o); return objects + 62 + 9 * (o - 1); }
static u32 props(int o) { u32 a = w(object(o) + 7); return a + 1 + 2 * b(a); }
static u32 prop(int o, int p) { u32 a = props(o), s; while ((s = b(a)) && (int)(s & 31) > p) a += (s >> 5) + 2; return s && (int)(s & 31) == p ? a : 0; }
static void take_out(int o) { u32 a = object(o); int up = b(a + 4), x; if (!up) return; if ((x = b(object(up) + 6)) == o) sb(object(up) + 6, b(a + 5)); else { while (x && b(object(x) + 5) != (u32)o) x = b(object(x) + 5); if (x) sb(object(x) + 5, b(a + 5)); } sb(a + 4, 0); sb(a + 5, 0); }
static void store(int x) { set(b(pc++), x & 0xffff); }
static void back(int x) { u16 *f = fp; int r = f[-1] >> 8; if (fp == stack) { quit_ = 1; return; } if (fp < stack + 4 || f[-2] > f - stack - 4) wrong("the calls are damaged", 0); pc = f[-4] << 16 | f[-3]; sp = f - 4; fp = stack + f[-2]; set(r, x & 0xffff); }
static void branch(int yes) { int c = b(pc++), to = c & 63; if (!(c & 64)) { to = to << 8 | b(pc++); if (to & 0x2000) to -= 0x4000; } if (!yes == !(c & 128)) { if (to == 0 || to == 1) back(to); else pc += to - 2; } }
static void call(u16 *v, int n) { u32 a = v[0] * 2; int k, i; if (!a) { store(0); return; } k = b(a++); if (k > 15) wrong("this is no routine", a - 1); { int r = b(pc++); push(pc >> 16); push(pc & 0xffff); push(fp - stack); push(r << 8 | k); fp = sp; } for (i = 0; i < k; i++, a += 2) push(i + 1 < n ? v[i + 1] : w(a)); pc = a; }
/* ---- what is typed ---- */
static void statusline(void)
{
	char t[40]; int c = column, i; if (plain) return; fflush(stdout); printf("\0337\033[1;1H\033[7m\033[K "); { int s = screen_, k = ninto; column = 0; ninto = 0; screen_ = 1; wlen = 0; if (get(16)) { int o = get(16); text(w(object(o) + 7) + 1, 0); } for (i = 0; i < wlen; i++) putchar(word[i]); wlen = 0; screen_ = s; ninto = k; }
	if (b(1) & 2) sprintf(t, "%d:%02d", get(17), get(18)); else sprintf(t, "%d points, %d moves", (s16)get(17), get(18)); printf("\033[1;%dH%s \033[0m\0338", width - (int)strlen(t), t); column = c;
}
static int line_(char *t, int n) { int l; lines = 0; fflush(stdout); if (!fgets(t, n, stdin)) { flush_(); putchar('\n'); leave(0); } l = strlen(t); if (l && t[l - 1] != '\n') { int c; while ((c = getchar()) != '\n' && c != EOF) ; } while (l && (t[l - 1] == '\n' || t[l - 1] == '\r')) t[--l] = 0; column = 0; return l; }
static u32 find(const u8 *t, int n)	/* a word in the dictionary */
{
	u8 z[6]; int k = 0, i; u32 v, x, seps = b(words), each = b(words + seps + 1), at = words + seps + 4; int lo = 0, hi = (s16)w(words + seps + 2) - 1;
	for (i = 0; i < n && k < 6; i++) { int c = t[i]; const char *p; static const char a2[] = "0123456789.,!?_#'\"/\\-:()"; if (c >= 'a' && c <= 'z') z[k++] = c - 'a' + 6; else if ((p = strchr(a2, c)) && c) { z[k++] = 5; if (k < 6) z[k++] = p - a2 + 8; } else { z[k++] = 5; if (k < 6) z[k++] = 6; if (k < 6) z[k++] = c >> 5; if (k < 6) z[k++] = c & 31; } }
	while (k < 6) z[k++] = 5; v = (u32)(z[0] << 10 | z[1] << 5 | z[2]) << 16 | 0x8000 | z[3] << 10 | z[4] << 5 | z[5];
	if (hi < 0) { for (i = 0; i < -hi - 1; i++) { x = at + i * each; if ((w(x) << 16 | w(x + 2)) == v) return x; } return 0; }
	while (lo <= hi) { int m = (lo + hi) / 2; x = at + m * each; x = w(x) << 16 | w(x + 2); if (x == v) return at + m * each; if (x < v) lo = m + 1; else hi = m - 1; } return 0;
}
static void sread(u32 t, u32 p)
{
	char l[200]; int n, i, k = 0, max = b(t), pmax = b(p); flush_(); statusline(); n = line_(l, sizeof l); if (n > max - 1) n = max > 1 ? max - 1 : 0; for (i = 0; i < n; i++) { int c = l[i]; if (c >= 'A' && c <= 'Z') c += 32; if (c < 32) c = ' '; sb(t + 1 + i, c); } sb(t + 1 + n, 0);
	for (i = 0; i < n && k < pmax; ) { u32 s, j; int from = i; if (b(t + 1 + i) == ' ') { i++; continue; } for (; i < n; i++) { u32 c = b(t + 1 + i); if (c == ' ') break; for (s = b(words), j = 0; j < s && b(words + 1 + j) != c; j++) ; if (j < s) { if (i == from) i++; break; } } s = find(mem + t + 1 + from, i - from); sw(p + 2 + 4 * k, s); sb(p + 4 + 4 * k, i - from); sb(p + 5 + 4 * k, from + 1); k++; }
	sb(p + 1, k);
}
/* ---- save: what differs from the story at its beginning, then the calls ---- */
static FILE *file(const char *how) { char l[60], f[160]; const char *h = getenv("HOME"), *s; int i; printf("Name [%s]: ", name); line_(l, sizeof l); if (!l[0]) strncpy(l, name, 50); for (i = 0; l[i]; i++) if (l[i] == '/' || l[i] < 33) l[i] = '_'; s = h && strlen(h) < 80 ? h : "/tmp"; sprintf(f, "%s/.adventure", s); mkdir(f, 0700); sprintf(f, "%s/.adventure/%s", s, l); return fopen(f, how); }
static u8 start(u32 a) { static u32 at = ~0u; static u8 t[256]; if (a / 256 != at) { at = a / 256; lseek(fd, at * 256, 0); if (read(fd, t, 256) < 0) return 0; } return t[a % 256]; }
static void put4(FILE *f, u32 v) { int i; for (i = 0; i < 4; i++) fputc(v >> 8 * i & 255, f); } static u32 get4(FILE *f) { u32 v = 0; int i; for (i = 0; i < 4; i++) v |= (u32)(fgetc(f) & 255) << 8 * i; return v; }
static int save(void) { FILE *f = file("w"); u32 a, n; int r; if (!f) return 0; put4(f, 0x33564441); put4(f, w(0x1c) << 16 | w(2)); put4(f, pc); put4(f, sp - stack); put4(f, fp - stack); for (n = 0; n < (u32)(sp - stack); n++) put4(f, stack[n]); for (a = 0; a < dyn; a++) { u8 x = mem[a] ^ start(a); fputc(x, f); if (!x) { for (n = 0; a + 1 < dyn && n < 255 && mem[a + 1] == start(a + 1); n++) a++; fputc(n, f); } } put4(f, 0x21444e45); r = !fflush(f); return !fclose(f) && r; }
static int restore(void)	/* 0: nothing has changed */
{
	FILE *f = file("r"); u32 a, n, p, s, q; u8 *m; u16 *st; if (!f) return 0; if (get4(f) != 0x33564441 || get4(f) != (w(0x1c) << 16 | w(2))) { fclose(f); printf("[this is no place in this story]\n"); return 0; } p = get4(f); s = get4(f); q = get4(f); if (s > DEEP || q > s || (q && q < 4) || p >= size || !(m = malloc(dyn))) { fclose(f); return 0; } if (!(st = malloc(DEEP * 2))) { free(m); fclose(f); return 0; }
	for (n = 0; n < s; n++) st[n] = get4(f); for (a = 0; a < dyn; a++) { int x = fgetc(f); if (x == EOF) break; m[a] = x ^ start(a); if (!x) for (n = fgetc(f); n && n < 256 && a + 1 < dyn; n--) a++, m[a] = start(a); } n = get4(f) == 0x21444e45; fclose(f);
	if (n) { u32 flags = w(16); memcpy(mem, m, dyn); memcpy(stack, st, s * 2); sp = stack + s; fp = stack + q; pc = p; sw(16, flags); } else printf("[the file is damaged]\n"); free(m); free(st); return n;
}
static void begin(void) { u32 a; lseek(fd, 0, 0); for (a = 0; a < here_; ) { int n = read(fd, mem + a, here_ - a); if (n <= 0) break; a += n; } sp = fp = stack; pc = w(6); mem[1] = (mem[1] & ~0x70) | (plain ? 0x10 : 0); ninto = 0; screen_ = 1; window = 0; }

static void one(int op, u32 a) 
{
	u16 v; int i; switch (op) {
	case 0: branch(!a); break; case 1: i = b(object(a) + 5); store(i); branch(i); break; case 2: i = b(object(a) + 6); store(i); branch(i); break; case 3: store(b(object(a) + 4)); break; case 4: store(a ? (b(a - 1) >> 5) + 1 : 0); break;
	case 5: poke_(a, (peek_(a) + 1) & 0xffff); break; case 6: poke_(a, (peek_(a) - 1) & 0xffff); break; case 7: text(a, 0); break; case 9: take_out(a); break; case 10: text(w(object(a) + 7) + 1, 0); break; case 11: back(a); break; case 12: pc += (s16)a - 2; break; case 13: text(a * 2, 0); break; case 14: v = peek_(a); store(v); break; case 15: store(~a); break; default: wrong("unknown instruction", 128 + op); }
}
static void two(int op, u16 *v, int n)
{
	u32 a = v[0], x = v[1], q; s16 s = a, t = x; int i; if (n < 2) wrong("an instruction without its second number", op);
	switch (op) {
	case 1: for (i = 1; i < n && v[i] != a; i++) ; branch(i < n); break; case 2: branch(s < t); break; case 3: branch(s > t); break; case 4: i = (s16)(peek_(a) - 1); poke_(a, i & 0xffff); branch(i < t); break; case 5: i = (s16)(peek_(a) + 1); poke_(a, i & 0xffff); branch(i > t); break;
	case 6: branch(b(object(a) + 4) == x); break; case 7: branch((a & x) == x); break; case 8: store(a | x); break; case 9: store(a & x); break; case 10: if (x > 31) wrong("there is no such attribute", x); branch(b(object(a) + x / 8) >> (7 - x % 8) & 1); break; case 11: q = object(a) + x / 8; if (x < 32) sb(q, b(q) | 128 >> x % 8); break; case 12: q = object(a) + x / 8; if (x < 32) sb(q, b(q) & ~(128 >> x % 8)); break;
	case 13: poke_(a, x); break; case 14: take_out(a); q = object(a); sb(q + 4, x); sb(q + 5, b(object(x) + 6)); sb(object(x) + 6, a); break; case 15: store(w((a + 2 * x) & 0xffff)); break; case 16: store(b((a + x) & 0xffff)); break;
	case 17: q = prop(a, x); store(!q ? w(objects + 2 * (x - 1)) : b(q) >> 5 ? w(q + 1) : b(q + 1)); break; case 18: q = prop(a, x); store(q ? q + 1 : 0); break; case 19: if (!x) q = props(a); else { q = prop(a, x); if (!q) wrong("there is no such property", x); q += (b(q) >> 5) + 2; } store(b(q) & 31); break;
	case 20: store(a + x); break; case 21: store(a - x); break; case 22: store(a * x); break; case 23: case 24: if (!t) wrong("division by zero", 0); store(op == 23 ? s / t : s % t); break; default: wrong("unknown instruction", op); }
}
static void many(int op, u16 *v, int n)
{
	u32 q; int i; switch (op) {
	case 0: call(v, n); break; case 1: sw((v[0] + 2 * v[1]) & 0xffff, v[2]); break; case 2: sb((v[0] + v[1]) & 0xffff, v[2] & 255); break; case 3: q = prop(v[0], v[1]); if (!q) wrong("there is no such property", v[1]); if (b(q) >> 5) sw(q + 1, v[2]); else sb(q + 1, v[2] & 255); break; case 4: sread(v[0], v[1]); break;
	case 5: put(v[0]); break; case 6: number((s16)v[0]); break; case 7: i = (s16)v[0]; if (i > 0) store(rand() % i + 1); else { srand(i ? -i : micros()); store(0); } break; case 8: push(v[0]); break; case 9: i = pop(); if (!v[0]) { poke_(0, i); break; } set(v[0] & 255, i); break; case 10: break; case 11: flush_(); window = v[0]; break;
	case 19: i = (s16)v[0]; if (i == 1) screen_ = 1; else if (i == -1) flush_(), screen_ = 0; else if (i == 3) { if (ninto == 8) wrong("too many texts at once", 8); into[ninto].at = v[1]; into[ninto++].n = 0; } else if (i == -3 && ninto) ninto--, sw(into[ninto].at, into[ninto].n); break; case 20: case 21: break; default: wrong("unknown instruction", 224 + op); }
}
static void none(int op)
{
	u32 a, s; int r; switch (op) {
	case 0: back(1); break; case 1: back(0); break; case 2: pc = text(pc, 0); break; case 3: pc = text(pc, 0); put(13); back(1); break; case 4: break; case 5: flush_(); r = save(); branch(r); break; case 6: flush_(); r = restore(); branch(r); break; case 7: flush_(); begin(); break; case 8: back(pop()); break; case 9: pop(); break; case 10: quit_ = 1; break; case 11: put(13); break; case 12: statusline(); break;
	case 13: for (a = 64, s = 0; a < size; a++) s += start(a); branch((s & 0xffff) == w(0x1c)); break; default: wrong("unknown instruction", 176 + op); }
}
static void run(void)
{
	while (!quit_) {
		u32 op = b(pc++), types; u16 v[4]; int n = 0, i;
#define OPERAND(t) ((t) == 0 ? (pc += 2, w(pc - 2)) : (t) == 1 ? b(pc++) : (u32)get(b(pc++)))
		if (op >= 0xc0) { types = b(pc++); for (i = 6; i >= 0 && (types >> i & 3) != 3; i -= 2) v[n++] = OPERAND(types >> i & 3); if (op < 0xe0) two(op & 31, v, n); else many(op & 31, v, n); }
		else if (op >= 0x80) { types = op >> 4 & 3; if (types == 3) none(op & 15); else { u32 x = OPERAND(types); one(op & 15, x); } }
		else { v[0] = op & 64 ? get(b(pc++)) : b(pc++); v[1] = op & 32 ? get(b(pc++)) : b(pc++); two(op & 31, v, 2); }
	}
}
int main(int argc, char **argv)
{
	const char *f = "/usr/local/share/adventure/story.z3", *s; u8 h[64]; int i; unsigned short z[4]; struct stat st; static char nm[32]; u32 k, keep = 72;
	plain = !isatty(0) || !isatty(1); if (!plain && !ioctl(1, 0x5413, z) && z[0] > 4 && z[1] > 19) height = z[0], width = z[1] - 1; else plain = 1;
	for (i = 1; i < argc; i++) if (!strcmp(argv[i], "-p")) plain = 1; else if (!strcmp(argv[i], "-w") && i + 1 < argc) { width = atoi(argv[++i]); if (width < 10) width = 10; } else if (!strcmp(argv[i], "-m") && i + 1 < argc) keep = atoi(argv[++i]); else if (argv[i][0] == '-') { printf("usage: adventure [-p] [-w WIDTH] [-m KB] [FILE.z3]\n"); return 1; } else f = argv[i];
	if ((fd = open(f, O_RDONLY, 0)) < 0 || read(fd, h, 64) != 64 || stat(f, &st)) { printf("adventure: %s cannot be read\n", f); return 1; } if (h[0] != 3) { printf("adventure: %s is %s\n", f, h[0] && h[0] < 9 ? "for another version of the Z-machine; only version 3, *.z3, runs here" : "no story"); return 1; }
	size = (h[0x1a] << 8 | h[0x1b]) * 2; if (!size || size > st.st_size) size = st.st_size; dyn = h[14] << 8 | h[15]; if (dyn < 64 || dyn > size) { printf("adventure: %s is damaged\n", f); return 1; }
	s = strrchr(f, '/'); strncpy(nm, s ? s + 1 : f, 30); if (strchr(nm, '.')) *strchr(nm, '.') = 0; name = nm;
	for (k = size; ; k = k / 4 * 3) { if (k < dyn) k = dyn; if (k <= keep * 1024 || k == dyn) { if ((mem = malloc(k))) break; if (k == dyn) { printf("adventure: not enough memory for this story (see free)\n"); return 1; } } } here_ = k; if (here_ < size && !(cache = malloc(PAGES * PSIZE))) { printf("adventure: not enough memory for this story (see free)\n"); return 1; } for (i = 0; i < PAGES; i++) page[i].no = -1;
	srand(micros()); begin(); words = w(8); objects = w(10); globals = w(12); abbrev = w(24); if (!plain) printf("\033[2J\033[2;%dr\033[%d;1H", height, height); run(); flush_(); putchar('\n'); leave(0); return 0;
}
