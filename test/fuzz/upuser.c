/* The half of up.c that has the names of user/: how `update` finds the pieces of its file in a flash with JFFS2. */
#include "../../user/pico.h"
#include "../../boot/crypto/monocypher-ed25519.h"
#include "up.h"
#undef FLASHED
int printf(const char *, ...); void *malloc(size_t); void free(void *); void abort(void);
long sys(long nr, ...) { return -1; } long pico(const char *a, char *b, u32 n) { return -1; } void flush(void) { } void ps(const char *s) { } void pf(const char *s, ...) { } u8 ofd; const char *me = "update"; char scratch[1920];
int bad(const char *s) { return 1; } int fail(const char *a, long e) { return 1; } int usage(void) { return 1; } u32 opts(int *c, char ***v, const char *s, const char **a) { return 0; }
#define VERSION "1.0"
static char L1[512], URL[320]; static int setting(const char *a, char *b, u32 n) { return 0; } static int unhex(u8 *a, const char *b, int n) { return -1; } static int call(const char *a, ...) { return 1; } void sha256(u32 *h, const u8 *p) { h[0] += p[0]; } const u32 shak[72];
#include "../../user/update.c"
#define F ((u8 *)0x10000000)
static u32 at; static u32 T[16];
static void table(void) { u32 i, c; int m; for (i = 0; i < 16; i++) { for (c = i, m = 0; m < 4; m++) c = c >> 1 ^ (c & 1 ? 0xedb88320 : 0); T[i] = c; } }
static u32 node(u8 *o, u32 ino, u32 ver, u32 pos, const void *d, u32 n)	/* one of JFFS2, with its sums right */
{
	u32 h[17] = { 0xe0021985, 68 + n, 0, ino, ver, 0100600, 0, pos + n, 0, 0, 0, pos, n, n, 0, 0, 0 };
	h[2] = crc_(0, (u8 *)h, 8, T); h[16] = crc_(0, (u8 *)h, 60, T); memcpy(o, h, 68); if (n) memcpy(o + 68, d, n); return (68 + n + 3) & ~3u;
}
static struct stage S; static struct node N[MOST];
static int piece(u32 pos, u8 *o, u32 n) { u32 i, k, p = 0; for (i = 0; i < S.n; i++) for (k = 0; k < (S.piece[i] & 4095); k++, p++) if (p >= pos && p < pos + n) o[p - pos] = F[(S.piece[i] >> 12) * 4 + k]; return p >= pos + n; }
int walk(void)
{
	static u8 img[8192], evil[4200], b[4096]; int bad_ = 0, i; table(); memset(F + 0x200000, 0xff, 0x200000); at = 0x200000;
	for (i = 0; i < 8192; i++) img[i] = i * 7;
	at += node(F + at, 9, 1, 0, img, 4096); at += node(F + at, 9, 2, 4096, img + 4096, 4096);
	if (stage(9, 8192, &S, N) || !piece(0, b, 4096) || memcmp(b, img, 4096)) printf("FAIL  a plain file is found\n"), bad_ = 1; else printf("ok    a plain file is found\n");
	/* a user writes a file whose contents look like a piece of root's, and removes it: JFFS2 then takes one bit from the head of its node */
	memset(b, 0x66, 4096); { u32 n = node(evil, 9, 77, 0, b, 4096); u32 o = at; at += node(F + at, 12, 1, 0, evil, n); F[o + 3] = 0xc0; }
	i = stage(9, 8192, &S, N); piece(0, b, 4096); if (!i && memcmp(b, img, 4096)) printf("FAIL  what a removed file holds is not taken for a piece\n"), bad_ = 1; else printf("ok    what a removed file holds is not taken for a piece\n");
	memset(F + 0x200000, 0xff, 0x200000); return bad_;
}
int flashwalk(const u8 *d, size_t n)	/* nodes as the input wants them, for the most part with their sums right */
{
	u32 i = 0, k, h[17]; static u8 fill[4096]; at = 0x200000 + (n & 1 ? 0 : 0x1f0000); memset(F + at, 0xff, 0x10000);
	while (i + 8 < n && at < 0x3fd000) { k = d[i] * 16; node(F + at, d[i + 1] & 3, d[i + 2], d[i + 3] * 256 + d[i + 4], fill, k); if (d[i + 5] < 60) memcpy(h, F + at, 68), ((u8 *)h)[d[i + 5]] = d[i + 6], d[i + 7] & 1 ? h[2] = crc_(0, (u8 *)h, 8, T) : 0, memcpy(F + at, h, 68); at += (d[i + 7] & 2 ? 68 : 68 + k + 3) & ~3u; i += 8; }
	if (i < n) memcpy(F + 0x3fffa0, d + i, n - i < 96 ? n - i : 96);
	stage(1, d[0] * 256, &S, N); return 0;
}
