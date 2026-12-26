#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <ctype.h>
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define STR(x) #x
#define XSTR(x) STR(x)
#define CAT(a, b) a##b
#define LOG(fmt, ...) printf("[" fmt "]\n", __VA_ARGS__)
#define TWICE(x) x x
#if defined(MAX) && !defined(NOPE) && (3 * 2 == 6)
#define GOOD 1
#elif 1
#define GOOD 2
#else
#define GOOD 3
#endif
typedef struct point { int x, y; } point;
struct node { struct node *next; int v; char name[8]; };
union u { int i; unsigned char b[4]; float f; };
enum color { RED, GREEN = 5, BLUE };
typedef int (*op)(int, int);
static int add(int a, int b) { return a + b; }
static int sub(int a, int b) { return a - b; }
static op ops[] = { add, sub, 0 };
static const char *names[] = { "add", "sub", "a \"quoted\" one\t|" };
int table[4][3] = { { 1, 2, 3 }, { 4, 5 }, [3] = { 7, 8, 9 } };
point corners[] = { { 1, 2 }, { .y = 4, .x = 3 }, { 5 } };
struct { char tag; short s; point p; const char *t; } mixed = { 'q', -5, { 10, 20 }, "text" };
int big[1000]; char msg[] = "hello"; float fs[3] = { 1.5, -2, 3e2 }; int *pbig = &big[10]; char *mid = msg + 1;
int fact(int n) { return n < 2 ? 1 : n * fact(n - 1); }
int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
int sum(int n, ...) { va_list a; int s = 0; va_start(a, n); while (n--) s += va_arg(a, int); va_end(a); return s; }
int seven(int a, int b, int c, int d, int e, int f, int g) { return a * 1000000 + b * 100000 + c * 10000 + d * 1000 + e * 100 + f * 10 + g; }
int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static int counter(void) { static int n = 40; return ++n; }
const char *kind(int c) { switch (c) { case 'a': case 'e': case 'i': return "vowel"; case ' ': return "blank"; default: if (isdigit(c)) break; return "other"; } return "digit"; }
void swap(point *a, point *b) { point t = *a; *a = *b; *b = t; }
op pick(int i) { return ops[i]; }
int (*pick2(int i))(int, int) { return i ? sub : add; }
unsigned crc(const char *s) { unsigned c = ~0u; int k; while (*s) { c ^= (unsigned char)*s++; for (k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320 & -(c & 1)); } return ~c; }
int main(int argc, char *argv[])
{
	int i, j, a[5] = { 5, 3, 9, 1, 7 }, *p; char buf[64]; point q = { 1, 2 }, r = { 3, 4 }; struct node *list = NULL, *n; union u u; float f; unsigned un = 3000000000u; short sh = 32767; signed char sc = 127; unsigned char uc = 255; bool ok;
	printf("%d %d %d\n", MAX(3, MAX(9, 4)), GOOD, CAT(1, 2)); LOG("%s=%d", XSTR(GOOD), GOOD); puts(STR(a "b" + c)); puts(TWICE("ab" "cd"));
	printf("%d %d %d %d %d\n", fact(10), fib(15), sum(6, 1, 2, 3, 4, 5, 6), seven(1, 2, 3, 4, 5, 6, 7), seven(fib(1), fib(3), fact(3), add(2, 2), 5, sub(9, 3), sum(2, 3, 4)));
	for (i = 0; ops[i]; i++) printf("%s %d %d\n", names[i], ops[i](7, 3), pick(i)(add(1, 1), sub(5, 2))); puts(names[2]); printf("%d %d\n", pick2(1)(3, 1), (*pick2(0))(3, 1));
	for (i = 0; i < 4; i++) for (j = 0; j < 3; j++) printf("%d%c", table[i][j], j == 2 ? '\n' : ' ');
	for (i = 0; i < (int)(sizeof corners / sizeof *corners); i++) printf("(%d,%d) ", corners[i].x, corners[i].y); printf("%u %u\n", (unsigned)sizeof(point), (unsigned)sizeof mixed);
	printf("%c %d %d %s %s\n", mixed.tag, mixed.s, mixed.p.y, mixed.t, mid); pbig[-1] = 5; pbig[2]++; printf("%d %d %d\n", big[9], big[12], (int)(pbig - big));
	qsort(a, 5, sizeof(int), cmp); for (p = a; p < a + 5; p++) printf("%d ", *p); putchar('\n');
	swap(&q, &r); printf("%d %d %d %d\n", q.x, q.y, r.x, r.y); r = q; r.x += 10; r.y <<= 2; r.x--; --r.y; printf("%d %d\n", r.x, r.y);
	for (i = 0; i < 3; i++) { n = malloc(sizeof *n); n->v = i * i; sprintf(n->name, "n%d", i); n->next = list; list = n; } for (n = list; n; n = n->next) printf("%s:%d ", n->name, n->v); while (list) n = list->next, free(list), list = n; putchar('\n');
	u.f = 1.0f; printf("%x %d\n", u.i, u.b[3]); f = 10; f /= 4; f += 0.25; printf("%.3f %d %g %g %e\n", f, (int)f, f * 1e10, fs[1], fs[2]); printf("%.4f %.4f %.3f %d\n", sin(1.0), sqrt(2), pow(2, 0.5), f > 2 && f < 3); f++; printf("%f\n", f);
	printf("%u %d %d %u %u\n", un, un > 5, (int)un < 0, un / 7, un % 7); sh++; sc++; uc++; printf("%d %d %d\n", sh, sc, uc); sc = 200; uc = -1; printf("%d %d %d %d\n", sc, uc, sc >> 1, -7 / 2); printf("%d %u %d\n", -7 % 3, -7u % 3, -16 >> 2);
	ok = 42; printf("%d %d %d\n", ok, !ok, !!f); i = 5; j = i++ + ++i; printf("%d %d %d\n", i, j, i-- - --i); printf("%d %d %d\n", counter(), counter() * 0 + 1, RED + GREEN + BLUE);
	for (p = a, i = 0; i < 5; i++) *p++ = i; *--p = 99; printf("%d %d %d\n", a[4], a[3], *a); strcpy(buf, "The "); strcat(buf, msg); printf("%s %d %s %.3s|%-8s|%8s|%05d|%+d|%x|%#o\n", buf, (int)strlen(buf), strchr(buf, 'h'), msg, "ab", "cd", 42, 7, 255, 8);
	printf("%s %s %s %s\n", kind('e'), kind(' '), kind('7'), kind('z')); printf("%08x\n", crc("123456789")); i = 0; do { if (i == 3) continue; if (i == 6) break; printf("%d", i); } while (++i < 10); putchar('\n');
	i = 0;
again:	if (i < 3) { i++; goto again; } printf("%d %s:%d\n", i, __func__, __LINE__ > 5);
	return 0;
}
