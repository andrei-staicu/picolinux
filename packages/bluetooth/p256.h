/* The curve P-256, as much of it as a shared secret needs. Numbers are eight words, the lowest first; inside they are x * 2^256 mod p. */
typedef unsigned u32; typedef unsigned long long u64; typedef unsigned char u8;
static const u32 P[8] = { ~0u, ~0u, ~0u, 0, 0, 0, 1, ~0u }, ORDER[8] = { 0xfc632551, 0xf3b9cac2, 0xa7179e84, 0xbce6faad, ~0u, ~0u, 0, ~0u },
	CB[8] = { 0x27d2604b, 0x3bce3c3e, 0xcc53b0f6, 0x651d06b0, 0x769886bc, 0xb3ebbd55, 0xaa3a93e7, 0x5ac635d8 },
	GX[8] = { 0xd898c296, 0xf4a13945, 0x2deb33a0, 0x77037d81, 0x63a440f2, 0xf8bce6e5, 0xe12c4247, 0x6b17d1f2 },
	GY[8] = { 0x37bf51f5, 0xcbb64068, 0x6b315ece, 0x2bce3357, 0x7c0f9e16, 0x8ee7eb4a, 0xfe1a7f9b, 0x4fe342e2 },
	R2[8] = { 3, 0, ~0u, 0xfffffffb, 0xfffffffe, ~0u, 0xfffffffd, 4 }, ONE[8] = { 1 };
typedef u32 fe[8];
static u32 add8(u32 *r, const u32 *a, const u32 *b) { u64 c = 0; for (int i = 0; i < 8; i++) c += (u64)a[i] + b[i], r[i] = c, c >>= 32; return c; }
static u32 sub8(u32 *r, const u32 *a, const u32 *b) { u64 c = 0; for (int i = 0; i < 8; i++) c = (u64)a[i] - b[i] - c, r[i] = c, c = c >> 63; return c; }
static int less(const u32 *a, const u32 *b) { fe t; return sub8(t, a, b); }
static int none(const u32 *a) { u32 x = 0; for (int i = 0; i < 8; i++) x |= a[i]; return !x; }
static void fadd(u32 *r, const u32 *a, const u32 *b) { if (add8(r, a, b) || !less(r, P)) sub8(r, r, P); }
static void fsub(u32 *r, const u32 *a, const u32 *b) { if (sub8(r, a, b)) add8(r, r, P); }
static void fmul(u32 *r, const u32 *a, const u32 *b)	/* a * b / 2^256; -1/p mod 2^32 is 1 */
{
	u32 t[10] = { 0 }; int i, j;
	for (i = 0; i < 8; i++) {
		u64 c = 0; for (j = 0; j < 8; j++) c += t[j] + (u64)a[j] * b[i], t[j] = c, c >>= 32; c += t[8]; t[8] = c; t[9] = c >> 32;
		u32 m = t[0]; c = (t[0] + (u64)m * P[0]) >> 32; for (j = 1; j < 8; j++) c += t[j] + (u64)m * P[j], t[j - 1] = c, c >>= 32; c += t[8]; t[7] = c; t[8] = t[9] + (c >> 32);
	}
	if (t[8] || !less(t, P)) sub8(t, t, P); memcpy(r, t, 32);
}
/* points: X, Y, Z with x = X / Z^2, y = Y / Z^3; Z = 0 is nowhere */
static void twice(u32 (*p)[8])
{
	fe d, g, b, a, t; if (none(p[2])) return; fmul(d, p[2], p[2]); fmul(g, p[1], p[1]); fmul(b, p[0], g);
	fsub(a, p[0], d); fadd(t, p[0], d); fmul(a, a, t); fadd(t, a, a); fadd(a, a, t); fadd(t, p[1], p[2]); fmul(t, t, t); fsub(t, t, g); fsub(p[2], t, d);
	fadd(b, b, b); fadd(b, b, b); fadd(t, b, b); fmul(p[0], a, a); fsub(p[0], p[0], t); fsub(b, b, p[0]); fmul(b, b, a); fmul(g, g, g); fadd(g, g, g); fadd(g, g, g); fadd(g, g, g); fsub(p[1], b, g);
}
static void plus(u32 (*p)[8], const u32 *x, const u32 *y, const u32 *one)	/* the other one has Z = 1 */
{
	fe zz, h, r, hh, v, t; if (none(p[2])) { memcpy(p[0], x, 32); memcpy(p[1], y, 32); memcpy(p[2], one, 32); return; }
	fmul(zz, p[2], p[2]); fmul(h, x, zz); fsub(h, h, p[0]); fmul(r, y, zz); fmul(r, r, p[2]); fsub(r, r, p[1]);
	if (none(h)) { if (none(r)) twice(p); else memset(p[2], 0, 32); return; }
	fmul(p[2], p[2], h); fmul(hh, h, h); fmul(h, hh, h); fmul(v, p[0], hh); fmul(p[0], r, r); fsub(p[0], p[0], h); fsub(p[0], p[0], v); fsub(p[0], p[0], v); fsub(v, v, p[0]); fmul(v, v, r); fmul(t, p[1], h); fsub(p[1], v, t);
}
/* k * (x, y), the affine result in rx, ry; 0 if (x, y) is no point of the curve or the result is nowhere */
static int p256_times(u32 *rx, u32 *ry, const u32 *k, const u32 *x, const u32 *y)
{
	fe a, b, one, t, u, p[3]; int i; if (!less(x, P) || !less(y, P)) return 0; fmul(a, x, R2); fmul(b, y, R2); fmul(one, ONE, R2);
	fmul(t, a, a); fmul(t, t, a); fsub(t, t, a); fsub(t, t, a); fsub(t, t, a); fmul(u, CB, R2); fadd(t, t, u); fmul(u, b, b); if (memcmp(t, u, 32)) return 0;
	memset(p, 0, sizeof p); for (i = 255; i >= 0; i--) { twice(p); if (k[i / 32] >> i % 32 & 1) plus(p, a, b, one); } if (none(p[2])) return 0;
	memcpy(t, one, 32); for (i = 255; i >= 0; i--) { fe e; u32 two[8] = { 2 }; sub8(e, P, two); fmul(t, t, t); if (e[i / 32] >> i % 32 & 1) fmul(t, t, p[2]); }	/* 1 / Z = Z^(p-2) */
	fmul(u, t, t); fmul(p[0], p[0], u); fmul(u, u, t); fmul(p[1], p[1], u); fmul(rx, p[0], ONE); fmul(ry, p[1], ONE); return 1;
}
static int p256_key(u32 *secret, u32 *x, u32 *y) { do { int fd = open("/dev/urandom", O_RDONLY, 0), n = read(fd, secret, 32); close(fd); if (n != 32) return 0; } while (none(secret) || !less(secret, ORDER)); return p256_times(x, y, secret, GX, GY); }
