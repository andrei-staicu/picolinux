/* TLS 1.3 for wget and curl: X25519, ChaCha20-Poly1305 or AES-128-GCM, SHA-256. The server has to prove who
 * it is: a chain of certificates (RSA, P-256, P-384) up to one of the authorities in /usr/share/ca-roots,
 * valid today, for this name. Certificates that were withdrawn are not noticed. */
#include "pico.h"
#include "../boot/crypto/monocypher.h"
#include "../boot/crypto/monocypher-ed25519.h"
#include "tls.h"
void sha256(u32 *h, const u8 *p); extern const u32 shak[];		/* text.c */
#define BIG 129				/* words of the largest number, and one */
struct hash { u32 h[8], n; u8 b[64]; };
struct dir { u8 key[32], iv[12], secret[32]; u32 seq; };
#define NREC (5 + 16384 + 256 + 4)
#define NHS 16384
struct tls {
	int fd; char line[8]; u8 aes, plain, over, bad, ccs; const char *why;
	struct dir in, out; struct hash log;
	u8 *rec; u32 room, have; u8 *data; u32 left;	/* a record from the net; what of it has not been read */
	u8 *hs; u32 nhs, used;				/* handshake messages, put together; only until it is done */
	u32 num[8][BIG], tmp[BIG + 2], pt[24][12];		/* numbers for the signatures */
	u8 buf[1200], rk[176]; u32 hm[16][4];
};
static struct tls *T; static const char *why_;
/* ---- hashes ---- */
static void hinit(struct hash *s) { memcpy(s->h, shak + 64, 32); s->n = 0; }
static void hadd(struct hash *s, const void *d, u32 n)
{ const u8 *p = d; while (n) { u32 at = s->n % 64, k = 64 - at < n ? 64 - at : n; memcpy(s->b + at, p, k); s->n += k; p += k; n -= k; if (s->n % 64 == 0) sha256(s->h, s->b); } }
static void hend(struct hash *s, u8 *o)
{
	u32 n = s->n, i; u8 z = 0x80, l[8] = { 0 }; hadd(s, &z, 1); z = 0; while (s->n % 64 != 56) hadd(s, &z, 1);
	l[3] = n >> 29; l[4] = n >> 21; l[5] = n >> 13; l[6] = n >> 5; l[7] = n << 3; hadd(s, l, 8);
	for (i = 0; i < 32; i++) o[i] = s->h[i / 4] >> (24 - i % 4 * 8);
}
static void hmac(u8 *o, const u8 *key, const void *d, u32 n)	/* the key has 32 bytes */
{
	struct hash s; u8 k[64]; int i; memset(k, 0x36, 64); for (i = 0; i < 32; i++) k[i] ^= key[i];
	hinit(&s); hadd(&s, k, 64); hadd(&s, d, n); hend(&s, o); for (i = 0; i < 64; i++) k[i] ^= 0x36 ^ 0x5c;
	hinit(&s); hadd(&s, k, 64); hadd(&s, o, 32); hend(&s, o);
}
static void expand(u8 *o, u32 n, const u8 *secret, const char *label, const u8 *ctx, u32 nc)	/* n is at most 32 */
{
	u8 b[96], r[32]; u32 l = strlen(label), k = 0; b[k++] = 0; b[k++] = n; b[k++] = l + 6; memcpy(b + k, "tls13 ", 6); k += 6; memcpy(b + k, label, l); k += l;
	b[k++] = nc; if (nc) memcpy(b + k, ctx, nc); k += nc; b[k++] = 1; hmac(r, secret, b, k); memcpy(o, r, n);
}
static void logged(u8 *o) { struct hash s = T->log; hend(&s, o); }
static void keys(struct dir *d) { expand(d->key, T->aes ? 16 : 32, d->secret, "key", NULL, 0); expand(d->iv, 12, d->secret, "iv", NULL, 0); d->seq = 0; }
/* ---- AES-128-GCM ---- */
static const u8 sbox[256] = {
	99, 124, 119, 123, 242, 107, 111, 197, 48, 1, 103, 43, 254, 215, 171, 118, 202, 130, 201, 125, 250, 89, 71, 240, 173, 212, 162, 175, 156, 164, 114, 192,
	183, 253, 147, 38, 54, 63, 247, 204, 52, 165, 229, 241, 113, 216, 49, 21, 4, 199, 35, 195, 24, 150, 5, 154, 7, 18, 128, 226, 235, 39, 178, 117,
	9, 131, 44, 26, 27, 110, 90, 160, 82, 59, 214, 179, 41, 227, 47, 132, 83, 209, 0, 237, 32, 252, 177, 91, 106, 203, 190, 57, 74, 76, 88, 207,
	208, 239, 170, 251, 67, 77, 51, 133, 69, 249, 2, 127, 80, 60, 159, 168, 81, 163, 64, 143, 146, 157, 56, 245, 188, 182, 218, 33, 16, 255, 243, 210,
	205, 12, 19, 236, 95, 151, 68, 23, 196, 167, 126, 61, 100, 93, 25, 115, 96, 129, 79, 220, 34, 42, 144, 136, 70, 238, 184, 20, 222, 94, 11, 219,
	224, 50, 58, 10, 73, 6, 36, 92, 194, 211, 172, 98, 145, 149, 228, 121, 231, 200, 55, 109, 141, 213, 78, 169, 108, 86, 244, 234, 101, 122, 174, 8,
	186, 120, 37, 46, 28, 166, 180, 198, 232, 221, 116, 31, 75, 189, 139, 138, 112, 62, 181, 102, 72, 3, 246, 14, 97, 53, 87, 185, 134, 193, 29, 158,
	225, 248, 152, 17, 105, 217, 142, 148, 155, 30, 135, 233, 206, 85, 40, 223, 140, 161, 137, 13, 191, 230, 66, 104, 65, 153, 45, 15, 176, 84, 187, 22 };
static void aeskey(const u8 *k) { u8 *r = T->rk, c = 1; int i; memcpy(r, k, 16); for (i = 16; i < 176; i += 4) { u8 t[4]; memcpy(t, r + i - 4, 4); if (i % 16 == 0) { u8 x = t[0]; t[0] = sbox[t[1]] ^ c; t[1] = sbox[t[2]]; t[2] = sbox[t[3]]; t[3] = sbox[x]; c = c << 1 ^ (c >> 7) * 0x1b; } r[i] = r[i - 16] ^ t[0]; r[i + 1] = r[i - 15] ^ t[1]; r[i + 2] = r[i - 14] ^ t[2]; r[i + 3] = r[i - 13] ^ t[3]; } }
static void aes(const u8 *in, u8 *o)
{
	u8 s[16], t[16]; int r, i; const u8 *k = T->rk; for (i = 0; i < 16; i++) s[i] = in[i] ^ k[i];
	for (r = 1; r <= 10; r++) {
		for (i = 0; i < 16; i++) t[i] = sbox[s[(i + i % 4 * 4) % 16]];
		k += 16;
		for (i = 0; i < 16; i += 4) {
			u8 a = t[i], b = t[i + 1], c = t[i + 2], d = t[i + 3], e = a ^ b ^ c ^ d;
			if (r == 10) { s[i] = a ^ k[i]; s[i + 1] = b ^ k[i + 1]; s[i + 2] = c ^ k[i + 2]; s[i + 3] = d ^ k[i + 3]; continue; }
			#define X2(x) (u8)((x) << 1 ^ ((x) >> 7) * 0x1b)
			s[i] = a ^ e ^ X2((u8)(a ^ b)) ^ k[i]; s[i + 1] = b ^ e ^ X2((u8)(b ^ c)) ^ k[i + 1]; s[i + 2] = c ^ e ^ X2((u8)(c ^ d)) ^ k[i + 2]; s[i + 3] = d ^ e ^ X2((u8)(d ^ a)) ^ k[i + 3];
		}
	}
	memcpy(o, s, 16);
}
static u32 get32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void put32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void half(u32 *v) { u32 c = v[3] & 1; v[3] = v[3] >> 1 | v[2] << 31; v[2] = v[2] >> 1 | v[1] << 31; v[1] = v[1] >> 1 | v[0] << 31; v[0] >>= 1; if (c) v[0] ^= 0xe1000000; }
static void ghash(u32 *y, const u8 *d, u32 n)
{
	while (n) {
		u8 b[16] = { 0 }; u32 k = n < 16 ? n : 16, z[4] = { 0 }; int i, j; memcpy(b, d, k); d += k; n -= k;
		for (i = 0; i < 4; i++) put32(b + 4 * i, y[i] ^ get32(b + 4 * i));
		for (i = 15; i >= 0; i--) for (j = 0; j < 2; j++) { u32 *m = T->hm[b[i] >> 4 * j & 15], q; if (i != 15 || j) for (q = 0; q < 4; q++) half(z); for (q = 0; q < 4; q++) z[q] ^= m[q]; }
		memcpy(y, z, 16);
	}
}
/* Encrypts or decrypts in place; the tag goes to tag. */
static void gcm(const struct dir *d, const u8 *nonce, u8 *p, u32 n, const u8 *ad, int enc, u8 *tag)
{
	u8 c[16], k[16] = { 0 }; u32 y[4] = { 0 }, i, j, o; aeskey(d->key); aes(k, k);
	for (i = 0; i < 4; i++) T->hm[8][i] = get32(k + 4 * i);
	memset(T->hm[0], 0, 16); for (i = 4; i; i >>= 1) { memcpy(T->hm[i], T->hm[2 * i], 16); half(T->hm[i]); }
	for (i = 2; i < 16; i *= 2) for (j = 1; j < i; j++) for (o = 0; o < 4; o++) T->hm[i + j][o] = T->hm[i][o] ^ T->hm[j][o];
	ghash(y, ad, 5); if (!enc) ghash(y, p, n);
	memcpy(c, nonce, 12);
	for (i = 0; i < n; i += 16) { put32(c + 12, i / 16 + 2); aes(c, k); for (j = 0; j < 16 && i + j < n; j++) p[i + j] ^= k[j]; }
	if (enc) ghash(y, p, n);
	memset(k, 0, 16); put32(k + 4, 40); put32(k + 12, n * 8); ghash(y, k, 16);
	put32(c + 12, 1); aes(c, k); for (i = 0; i < 16; i++) tag[i] = k[i] ^ y[i / 4] >> (24 - i % 4 * 8);
}
/* ---- numbers: little-endian words, Montgomery multiplication ---- */
static int cmp_(const u32 *a, const u32 *b, u32 n) { while (n--) if (a[n] != b[n]) return a[n] < b[n] ? -1 : 1; return 0; }
static u32 sub_(u32 *r, const u32 *a, const u32 *b, u32 n) { u64 c = 0; u32 i; for (i = 0; i < n; i++) { c = (u64)a[i] - b[i] - c; r[i] = c; c = c >> 63; } return c; }
static u32 add_(u32 *r, const u32 *a, const u32 *b, u32 n) { u64 c = 0; u32 i; for (i = 0; i < n; i++) { c += (u64)a[i] + b[i]; r[i] = c; c >>= 32; } return c; }
static void load_(u32 *r, u32 n, const u8 *p, u32 l) { u32 i; memset(r, 0, 4 * n); for (i = 0; i < l && i < 4 * n; i++) r[i / 4] |= (u32)p[l - 1 - i] << i % 4 * 8; }
static u32 inv32(u32 m) { u32 x = m, i; for (i = 0; i < 4; i++) x *= 2 - m * x; return -x; }
static void mul_(u32 *r, const u32 *a, const u32 *b, const u32 *m, u32 mi, u32 n)	/* a * b / 2^(32n) mod m */
{
	u32 *t = T->tmp, i, j; memset(t, 0, 4 * n + 8);
	for (i = 0; i < n; i++) {
		u64 c = 0; u32 x = b[i], q; for (j = 0; j < n; j++) { c += (u64)a[j] * x + t[j]; t[j] = c; c >>= 32; }
		c += t[n]; t[n] = c; t[n + 1] = c >> 32; q = t[0] * mi;
		c = ((u64)q * m[0] + t[0]) >> 32; for (j = 1; j < n; j++) { c += (u64)q * m[j] + t[j]; t[j - 1] = c; c >>= 32; }
		c += t[n]; t[n - 1] = c; t[n] = t[n + 1] + (u32)(c >> 32);
	}
	if (t[n] || cmp_(t, m, n) >= 0) sub_(r, t, m, n); else memcpy(r, t, 4 * n);
}
static void square2(u32 *r, const u32 *m, u32 n)	/* 2^(64n) mod m, which turns numbers into Montgomery form */
{ u32 i; memset(r, 0, 4 * n); r[0] = 1; for (i = 0; i < 64 * n; i++) if (add_(r, r, r, n) || cmp_(r, m, n) >= 0) sub_(r, r, m, n); }
/* ---- RSA ---- */
struct key { u8 type; const u8 *d; u32 n; };	/* 1 RSA, 2 P-256, 3 P-384 */
static u32 rsa(const struct key *k, const u8 *sig, u32 ns)	/* the opened signature goes to buf: its length, or 0 */
{
	u32 *m = T->num[0], *r2 = T->num[1], *a = T->num[2], *x = T->num[3], n = (k->n + 3) / 4, mi, i;
	if (k->n < 256 || k->n > 512 || ns != k->n || !(k->d[k->n - 1] & 1)) return 0;
	load_(m, n, k->d, k->n); load_(a, n, sig, ns); if (cmp_(a, m, n) >= 0) return 0;
	mi = inv32(m[0]); square2(r2, m, n); mul_(a, a, r2, m, mi, n); memcpy(x, a, 4 * n);
	for (i = 0; i < 16; i++) mul_(x, x, x, m, mi, n);	/* the exponent is 65537 */
	mul_(x, x, a, m, mi, n); memset(a, 0, 4 * n); a[0] = 1; mul_(x, x, a, m, mi, n);
	for (i = 0; i < k->n; i++) T->buf[k->n - 1 - i] = x[i / 4] >> i % 4 * 8;
	return k->n;
}
static void hash_of(u8 *o, u32 size, const u8 *d, u32 n)	/* 32, 48 or 64 bytes */
{
	static const u64 iv384[8] = { 0xcbbb9d5dc1059ed8ull, 0x629a292a367cd507ull, 0x9159015a3070dd17ull, 0x152fecd8f70e5939ull, 0x67332667ffc00b31ull, 0x8eb44a8768581511ull, 0xdb0c2e0d64f98fa7ull, 0x47b5481dbefa4fa4ull };
	if (size == 32) { struct hash s; hinit(&s); hadd(&s, d, n); hend(&s, o); }
	else { crypto_sha512_ctx s; u8 r[64]; crypto_sha512_init(&s); if (size == 48) memcpy(s.hash, iv384, 64); crypto_sha512_update(&s, d, n); crypto_sha512_final(&s, r); memcpy(o, r, size); }
}
static int rsa_pkcs(const struct key *k, const u8 *h, u32 nh, const u8 *sig, u32 ns)
{
	static const u8 head[19] = { 0x30, 0, 0x30, 0x0d, 6, 9, 0x60, 0x86, 0x48, 1, 0x65, 3, 4, 2, 0, 5, 0, 4, 0 }; u32 n = rsa(k, sig, ns), i; u8 *b = T->buf, x[19];
	if (n < nh + 30) return 0;
	memcpy(x, head, 19); x[1] = 17 + nh; x[14] = nh == 32 ? 1 : nh == 48 ? 2 : 3; x[18] = nh;
	if (b[0] || b[1] != 1 || memcmp(b + n - nh, h, nh) || memcmp(b + n - nh - 19, x, 19) || b[n - nh - 20]) return 0;
	for (i = 2; i < n - nh - 20; i++) if (b[i] != 0xff) return 0;
	return 1;
}
static int rsa_pss(const struct key *k, const u8 *h, u32 nh, const u8 *sig, u32 ns)	/* the salt is as long as the hash */
{
	u32 n = rsa(k, sig, ns), nd = n - nh - 1, i, c; u8 *b = T->buf, *g = b + 600, r[64];	/* moduli here always fill their bytes */
	if (n < 2 * nh + 2 || b[n - 1] != 0xbc || b[0] & 0x80) return 0;
	for (i = c = 0; i < nd; c++) { memcpy(g, b + nd, nh); put32(g + nh, c); hash_of(r, nh, g, nh + 4); u32 j; for (j = 0; j < nh && i < nd; j++) b[i++] ^= r[j]; }
	b[0] &= 0x7f; for (i = 0; i < nd - nh - 1; i++) if (b[i]) return 0;
	if (b[i] != 1) return 0;
	memset(g, 0, 8); memcpy(g + 8, h, nh); memcpy(g + 8 + nh, b + i + 1, nh); hash_of(r, nh, g, 8 + 2 * nh); return !memcmp(r, b + nd, nh);
}
/* ---- elliptic curves ---- */
static const struct curve { u32 n, p[12], q[12], b[12], x[12], y[12]; } curves[2] = {	/* P-256, P-384: size, prime, order, b, base point */
	{ 8,
	  { 0xffffffff, 0xffffffff, 0xffffffff, 0x00000000, 0x00000000, 0x00000000, 0x00000001, 0xffffffff },
	  { 0xfc632551, 0xf3b9cac2, 0xa7179e84, 0xbce6faad, 0xffffffff, 0xffffffff, 0x00000000, 0xffffffff },
	  { 0x27d2604b, 0x3bce3c3e, 0xcc53b0f6, 0x651d06b0, 0x769886bc, 0xb3ebbd55, 0xaa3a93e7, 0x5ac635d8 },
	  { 0xd898c296, 0xf4a13945, 0x2deb33a0, 0x77037d81, 0x63a440f2, 0xf8bce6e5, 0xe12c4247, 0x6b17d1f2 },
	  { 0x37bf51f5, 0xcbb64068, 0x6b315ece, 0x2bce3357, 0x7c0f9e16, 0x8ee7eb4a, 0xfe1a7f9b, 0x4fe342e2 } },
	{ 12,
	  { 0xffffffff, 0x00000000, 0x00000000, 0xffffffff, 0xfffffffe, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff },
	  { 0xccc52973, 0xecec196a, 0x48b0a77a, 0x581a0db2, 0xf4372ddf, 0xc7634d81, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff },
	  { 0xd3ec2aef, 0x2a85c8ed, 0x8a2ed19d, 0xc656398d, 0x5013875a, 0x0314088f, 0xfe814112, 0x181d9c6e, 0xe3f82d19, 0x988e056b, 0xe23ee7e4, 0xb3312fa7 },
	  { 0x72760ab7, 0x3a545e38, 0xbf55296c, 0x5502f25d, 0x82542a38, 0x59f741e0, 0x8ba79b98, 0x6e1d3b62, 0xf320ad74, 0x8eb1c71e, 0xbe8b0537, 0xaa87ca22 },
	  { 0x90ea0e5f, 0x7a431d7c, 0x1d7e819d, 0x0a60b1ce, 0xb5f0b8c0, 0xe9da3113, 0x289a147c, 0xf8f41dbd, 0x9292dc29, 0x5d9e98bf, 0x96262c6f, 0x3617de4a } },
};
static const struct curve *C; static u32 cn, ci;
#define V(i) (T->pt[i])
static void fm(int r, int a, int b) { mul_(V(r), V(a), V(b), C->p, ci, cn); }
static void fa(int r, int a, int b) { if (add_(V(r), V(a), V(b), cn) || cmp_(V(r), C->p, cn) >= 0) sub_(V(r), V(r), C->p, cn); }
static void fs(int r, int a, int b) { if (sub_(V(r), V(a), V(b), cn)) add_(V(r), V(r), C->p, cn); }
static int zero(int a) { u32 i, x = 0; for (i = 0; i < cn; i++) x |= V(a)[i]; return !x; }
/* points are three numbers in a row: X, Y, Z (Jacobian); Z = 0 is the point at infinity. 18 to 23 are for passing results */
static void twice(int p)
{
	if (zero(p + 2)) return;
	fm(18, p + 2, p + 2); fm(19, p + 1, p + 1); fm(20, p, 19);			/* delta gamma beta */
	fs(21, p, 18); fa(22, p, 18); fm(21, 21, 22); fa(22, 21, 21); fa(21, 22, 21);	/* alpha */
	fa(22, p + 1, p + 2); fm(22, 22, 22); fs(22, 22, 19); fs(p + 2, 22, 18);
	fa(20, 20, 20); fa(20, 20, 20); fa(22, 20, 20); fm(p, 21, 21); fs(p, p, 22);
	fs(20, 20, p); fm(20, 21, 20); fm(19, 19, 19); fa(19, 19, 19); fa(19, 19, 19); fa(19, 19, 19); fs(p + 1, 20, 19);
}
static void plus(int p, int q)
{
	if (zero(q + 2)) return;
	if (zero(p + 2)) { memcpy(V(p), V(q), 3 * 48); return; }
	fm(18, p + 2, p + 2); fm(19, q + 2, q + 2); fm(20, p, 19); fm(21, q, 18);	/* Z1Z1 Z2Z2 U1 U2 */
	fm(19, 19, q + 2); fm(19, 19, p + 1); fm(18, 18, p + 2); fm(18, 18, q + 1);	/* S1 S2 */
	fs(21, 21, 20); fs(18, 18, 19);							/* H r */
	if (zero(21)) { if (zero(18)) twice(p); else memset(V(p + 2), 0, 48); return; }
	fm(p + 2, p + 2, q + 2); fm(p + 2, p + 2, 21); fm(22, 21, 21); fm(23, 22, 21); fm(20, 20, 22);	/* HH HHH V */
	fm(p, 18, 18); fs(p, p, 23); fs(p, p, 20); fs(p, p, 20); fs(20, 20, p); fm(20, 20, 18); fm(19, 19, 23); fs(p + 1, 20, 19);
}
static const u8 *der_int(const u8 **p, const u8 *e, u32 *l) { const u8 *q = *p; if (e - q < 3 || q[0] != 2 || q[1] > 127 || !q[1] || q + 2 + q[1] > e) return NULL; *l = q[1]; q += 2; *p = q + *l; while (*l > 1 && !*q) q++, --*l; return q; }
static int ecdsa(const struct key *k, const u8 *h, u32 nh, const u8 *sig, u32 ns)
{
	const u8 *p = sig, *e = sig + ns, *r, *s; u32 lr, ls, i, qi; u32 *q, *rr = V(15), *u1 = V(16), *u2 = V(17), *t = T->num[0], *t2 = T->num[1], *t3 = T->num[2]; int j;
	C = &curves[k->type - 2]; cn = C->n; q = (u32 *)C->q; ci = inv32(C->p[0]); qi = inv32(q[0]);
	if (k->n != 8 * cn || ns < 8 || p[0] != 0x30) return 0;
	if (p[1] == 0x81) { if (p[2] != ns - 3) return 0; p += 3; } else { if (p[1] != ns - 2) return 0; p += 2; }
	if (!(r = der_int(&p, e, &lr)) || !(s = der_int(&p, e, &ls)) || p != e || lr > 4 * cn || ls > 4 * cn) return 0;
	load_(rr, cn, r, lr); load_(t, cn, s, ls); memset(t2, 0, 48);
	if (!cmp_(rr, t2, cn) || !cmp_(t, t2, cn) || cmp_(rr, q, cn) >= 0 || cmp_(t, q, cn) >= 0) return 0;
	square2(t2, q, cn); mul_(t, t, t2, q, qi, cn);			/* 1/s = s^(q-2) */
	memcpy(t3, q, 4 * cn); t3[0] -= 2; memcpy(u1, t, 4 * cn);
	for (j = 32 * cn - 2; j >= 0; j--) { mul_(u1, u1, u1, q, qi, cn); if (t3[j / 32] >> j % 32 & 1) mul_(u1, u1, t, q, qi, cn); }
	mul_(u2, u1, rr, q, qi, cn); load_(t, cn, h, nh < 4 * cn ? nh : 4 * cn); if (cmp_(t, q, cn) >= 0) sub_(t, t, q, cn); mul_(u1, u1, t, q, qi, cn);
	/* 0..2 the sum, 3..5 G, 6..8 Q, 9..11 G + Q; 12 is 2^(64n) */
	memset(T->pt, 0, 12 * 48); square2(V(12), C->p, cn); memset(V(13), 0, 48); V(13)[0] = 1; fm(13, 13, 12);
	mul_(V(3), C->x, V(12), C->p, ci, cn); mul_(V(4), C->y, V(12), C->p, ci, cn); memcpy(V(5), V(13), 48);
	load_(V(6), cn, k->d, 4 * cn); load_(V(7), cn, k->d + 4 * cn, 4 * cn); if (cmp_(V(6), C->p, cn) >= 0 || cmp_(V(7), C->p, cn) >= 0) return 0;
	fm(6, 6, 12); fm(7, 7, 12); memcpy(V(8), V(13), 48);
	mul_(V(14), C->b, V(12), C->p, ci, cn); fm(18, 6, 6); fm(18, 18, 6); fs(18, 18, 6); fs(18, 18, 6); fs(18, 18, 6); fa(18, 18, 14); fm(19, 7, 7); if (cmp_(V(18), V(19), cn)) return 0;	/* on the curve? */
	memcpy(V(9), V(3), 144); plus(9, 6);
	for (j = 32 * cn - 1; j >= 0; j--) { i = (u1[j / 32] >> j % 32 & 1) | (u2[j / 32] >> j % 32 & 1) << 1; twice(0); if (i) plus(0, 3 * i); }
	if (zero(2)) return 0;
	fm(18, 2, 2);			/* X = r Z^2, where r may have lost the order once */
	fm(19, 15, 12); fm(19, 19, 18); if (!cmp_(V(19), V(0), cn)) return 1;
	if (add_(t, rr, q, cn) || cmp_(t, C->p, cn) >= 0) return 0;
	memcpy(V(19), t, 4 * cn); fm(19, 19, 12); fm(19, 19, 18); return !cmp_(V(19), V(0), cn);
}
/* ---- certificates ---- */
struct der { const u8 *p, *e; };
static int tlv(struct der *d, int tag, struct der *in)	/* takes the next element, which must have this tag (0: any); returns the tag */
{
	const u8 *p = d->p; u32 l, k; int t; if (d->e - p < 2) return 0;
	t = *p++; l = *p++; if (l > 127) { k = l & 127; if (!k || k > 3 || d->e - p < (int)k) return 0; for (l = 0; k--; ) l = l << 8 | *p++; }
	if ((u32)(d->e - p) < l || (tag && t != tag)) return 0;
	d->p = p + l; in->p = p; in->e = p + l; return t;		/* both may be the same */
}
struct cert { struct der tbs, issuer, subject, sig, names; struct key key; u8 sigtype, hash, ca, server; u32 from, to; };	/* sigtype: 1 RSA, 2 ECDSA */
static u32 when_(struct der *d)	/* UTCTime or GeneralizedTime */
{
	struct der v; int t = tlv(d, 0, &v), y, i, x[6] = { 0 }; const u8 *p = v.p; u32 n;
	if (t != 0x17 && t != 0x18) return 0;
	n = v.e - v.p; if (n != (t == 0x17 ? 13u : 15u)) return 0;
	if (t == 0x17) y = (p[0] - '0') * 10 + p[1] - '0', y += y < 50 ? 2000 : 1900, p += 2; else y = (p[0] - '0') * 1000 + (p[1] - '0') * 100 + (p[2] - '0') * 10 + p[3] - '0', p += 4;
	for (i = 1; i < 6; i++, p += 2) x[i] = (p[0] - '0') * 10 + p[1] - '0';
	if (y > 2105) return ~0u;
	if (y < 1970 || x[1] < 1 || x[1] > 12) return 1;
	return days(y, x[1], x[2]) * 86400 + x[3] * 3600 + x[4] * 60 + x[5];
}
static int same(struct der *a, const char *s, u32 n) { return (u32)(a->e - a->p) == n && !memcmp(a->p, s, n); }
static const char *parse(struct cert *c, const u8 *p, u32 n)	/* NULL when it is understood */
{
	static const char odd[] = "a certificate cannot be read"; struct der d = { p, p + n }, x, y, z, a, o; int t;
	memset(c, 0, sizeof *c); c->server = 1;
	if (!tlv(&d, 0x30, &x) || d.p != d.e) return odd;
	c->tbs.p = x.p; if (!tlv(&x, 0x30, &y)) return odd;
	c->tbs.e = x.p; if (!tlv(&x, 0x30, &a) || !tlv(&a, 6, &o) || !tlv(&x, 3, &c->sig) || c->sig.e - c->sig.p < 9 || *c->sig.p++) return odd;
	if (same(&o, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0b", 9)) c->sigtype = 1, c->hash = 32; else if (same(&o, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0c", 9)) c->sigtype = 1, c->hash = 48; else if (same(&o, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x0d", 9)) c->sigtype = 1, c->hash = 64;
	else if (same(&o, "\x2a\x86\x48\xce\x3d\x04\x03\x02", 8)) c->sigtype = 2, c->hash = 32; else if (same(&o, "\x2a\x86\x48\xce\x3d\x04\x03\x03", 8)) c->sigtype = 2, c->hash = 48;
	z = y; if (tlv(&z, 0xa0, &a)) y = z;		/* version */
	if (!tlv(&y, 2, &a) || !tlv(&y, 0x30, &a)) return odd;		/* number, algorithm */
	c->issuer.p = y.p; if (!tlv(&y, 0x30, &a)) return odd;
	c->issuer.e = y.p; if (!tlv(&y, 0x30, &a)) return odd;
	if (!(c->from = when_(&a)) || !(c->to = when_(&a))) return odd;
	c->subject.p = y.p; if (!tlv(&y, 0x30, &a)) return odd;
	c->subject.e = y.p; if (!tlv(&y, 0x30, &z) || !tlv(&z, 0x30, &a) || !tlv(&a, 6, &o) || !tlv(&z, 3, &z) || z.p == z.e || *z.p++) return odd;
	if (same(&o, "\x2a\x86\x48\x86\xf7\x0d\x01\x01\x01", 9)) {
		struct der m, ex; if (!tlv(&z, 0x30, &z) || !tlv(&z, 2, &m) || !tlv(&z, 2, &ex)) return odd;
		while (m.p < m.e && !*m.p) m.p++;
		if (same(&ex, "\1\0\1", 3)) c->key.type = 1, c->key.d = m.p, c->key.n = m.e - m.p;
	} else if (same(&o, "\x2a\x86\x48\xce\x3d\x02\x01", 7) && tlv(&a, 6, &o) && z.p < z.e && *z.p == 4) {
		c->key.d = z.p + 1; c->key.n = z.e - z.p - 1;
		if (same(&o, "\x2a\x86\x48\xce\x3d\x03\x01\x07", 8) && c->key.n == 64) c->key.type = 2; else if (same(&o, "\x2b\x81\x04\x00\x22", 5) && c->key.n == 96) c->key.type = 3;
	}
	while (y.p < y.e) {
		if (!(t = tlv(&y, 0, &a))) return odd;
		if (t != 0xa3) continue;
		if (!tlv(&a, 0x30, &x)) return odd;
		while (x.p < x.e) {
			int must = 0, id; if (!tlv(&x, 0x30, &z) || !tlv(&z, 6, &o)) return odd;
			a = z; if (tlv(&a, 1, &d)) must = d.p < d.e && *d.p, z = a;
			if (!tlv(&z, 4, &a)) return odd;
			id = o.e - o.p == 3 && o.p[0] == 0x55 && o.p[1] == 0x1d ? o.p[2] : 0;
			if (id == 17) { if (!tlv(&a, 0x30, &c->names)) return odd; }
			else if (id == 19) { if (!tlv(&a, 0x30, &d)) return odd; if (tlv(&d, 1, &o)) c->ca = o.p < o.e && *o.p; }
			else if (id == 37) { c->server = 0; if (!tlv(&a, 0x30, &d)) return odd; while (tlv(&d, 6, &o)) if (same(&o, "\x2b\x06\x01\x05\x05\x07\x03\x01", 8) || same(&o, "\x55\x1d\x25\x00", 4)) c->server = 1; }
			else if (must && id != 15 && id != 32) return "a certificate has a condition that is not understood here";
		}
	}
	return NULL;
}
static int signed_by(const struct key *k, const struct cert *c)
{
	u8 h[64]; if (!k->type || !c->sigtype || (k->type == 1) != (c->sigtype == 1)) return 0;
	hash_of(h, c->hash, c->tbs.p, c->tbs.e - c->tbs.p);
	return k->type == 1 ? rsa_pkcs(k, h, c->hash, c->sig.p, c->sig.e - c->sig.p) : ecdsa(k, h, c->hash, c->sig.p, c->sig.e - c->sig.p);
}
static int low(int c) { return c >= 'A' && c <= 'Z' ? c | 32 : c; }
static int named(const struct cert *c, const char *host)
{
	struct der l = c->names, n; int t; u32 i, k = strlen(host);
	while (l.p < l.e && (t = tlv(&l, 0, &n))) {
		const char *h = host; u32 m = n.e - n.p; const u8 *p = n.p;
		if (t == 0x87 && m == 4) { const char *q = host; for (i = 0; i < 4; i++) { if (*q < '0' || *q > '9' || num(q, &q) != p[i] || *q != (i < 3 ? '.' : 0)) break; if (i < 3) q++; } if (i == 4) return 1; continue; }
		if (t != 0x82) continue;
		if (m > 2 && p[0] == '*' && p[1] == '.') { if (!(h = strchr(host, '.')) || !strchr(h + 1, '.')) continue; p++; m--; }
		if (m != k - (h - host)) continue;
		for (i = 0; i < m && low(p[i]) == low(h[i]); i++) ;
		if (i == m) return 1;
	}
	return 0;
}
static int trusted(const struct cert *c)	/* signed by one of the authorities? */
{
	const char *file = env("SSL_CERT_FILE"); u8 h[32], e[20]; struct key k; int fd = sys(NR_open, file ? file : "/usr/share/ca-roots", 0, 0); if (fd < 0) return 0;
	hash_of(h, 32, c->issuer.p, c->issuer.e - c->issuer.p);
	while (sys(NR_read, fd, e, 20) == 20) {
		k.type = e[16]; k.n = e[18] << 8 | e[19]; k.d = T->buf + 640; if (k.n > 512) break;
		if (memcmp(e, h, 16)) { sys(NR_lseek, fd, k.n, 1); continue; }
		if (sys(NR_read, fd, T->buf + 640, k.n) != (long)k.n) break;
		if (signed_by(&k, c)) { sys(NR_close, fd); return 1; }
	}
	sys(NR_close, fd); return 0;
}
/* The Certificate message: NULL when it is good; the server's key is in *key either way. */
static const char *chain(const u8 *p, u32 n, const char *host, int check, struct key *key)
{
	const u8 *e = p + n, *at[10]; u32 len[10], k = 0, i, depth, used = 0; struct cert c, d; struct ts now; const char *w;
	if (n < 4 || p[0]) return "the server sent no certificate";
	for (p += 4; e - p > 5 && k < 10; k++) { len[k] = p[0] << 16 | p[1] << 8 | p[2]; p += 3; if ((u32)(e - p) < len[k] + 2) return "a certificate was cut short"; at[k] = p; p += len[k]; i = p[0] << 8 | p[1]; p += 2; if ((u32)(e - p) < i) return "a certificate was cut short"; p += i; }
	if (!k) return "the server sent no certificate";
	if ((w = parse(&c, at[0], len[0]))) return w;
	*key = c.key; if (!check) return NULL;
	{ int i; for (i = 0; sys(NR_clock_gettime, 0, &now), now.s < 1700000000 && i < 30; i++) nap(500); }	/* right after the start it still comes from the network */
	if (now.s < 1700000000) return "the clock is not set, so certificates cannot be checked (see date)";
	if (!named(&c, host)) return "the certificate is for another name";
	if (!c.server) return "the certificate is not for servers";
	for (depth = 0; depth < 8; depth++) {
		if ((u32)now.s < c.from) return "a certificate is not valid yet"; if ((u32)now.s > c.to) return "a certificate has expired";
		if (depth && !c.ca) return "a certificate was signed by somebody who may not";
		if (trusted(&c)) return NULL;
		for (i = 1; i < k; i++) if (!(used >> i & 1) && !parse(&d, at[i], len[i]) && d.subject.e - d.subject.p == c.issuer.e - c.issuer.p && !memcmp(d.subject.p, c.issuer.p, c.issuer.e - c.issuer.p) && signed_by(&d.key, &c)) break;
		if (i == k) return "nobody known here vouches for the certificate";
		used |= 1 << i; c = d;
	}
	return "the chain of certificates is too long";
}
/* ---- records ---- */
static void nonce_(const struct dir *d, u8 *n) { u8 s[4]; int i; put32(s, d->seq); memcpy(n, d->iv, 12); for (i = 0; i < 4; i++) n[8 + i] ^= s[i]; }
static int send_(int type, const void *d, u32 n)
{
	u8 *b = T->buf, tag[16], nonce[12]; crypto_aead_ctx a;
	memcpy(b + 5, d, n); b[0] = T->plain ? type : 23; b[1] = 3; b[2] = 3;
	if (!T->plain) { b[5 + n++] = type; b[3] = (n + 16) >> 8; b[4] = n + 16; nonce_(&T->out, nonce); if (T->aes) gcm(&T->out, nonce, b + 5, n, b, 1, tag); else crypto_aead_init_ietf(&a, T->out.key, nonce), crypto_aead_write(&a, b + 5, tag, b, 5, b + 5, n); T->out.seq++; memcpy(b + 5 + n, tag, 16); n += 16; }
	else b[3] = n >> 8, b[4] = n;
	return say(T->fd, (char *)b, n + 5);
}
/* The next record: its type with data and left set; 0 nothing yet, -1 the end or an error. */
static int record(void)
{
	u8 *b = T->rec, nonce[12], tag[16]; u32 n, need; long r; int type; crypto_aead_ctx a; if (!b) return -1;
again:	for (;;) {
		need = T->have < 5 ? 5 : 5 + (b[3] << 8 | b[4]); if (need > NREC) return T->why = "a record is too long", -1;
		if (need > T->room) {	/* most servers send small ones, so room for the largest is there only when it comes */
			u8 h[5]; long m; memcpy(h, b, 5); sys(NR_munmap, b, T->room); T->rec = NULL; T->room = (need + 4095) & ~4095u; m = sys(NR_mmap2, 0, T->room, 3, 0x22, -1, 0); if (BADPTR(m)) return T->over = 1, T->why = "not enough memory", -1;
			T->rec = b = (u8 *)m; memcpy(b, h, 5);
		}
		if (T->have >= 5 && T->have == need) break;
		if ((r = hear(T->fd, (char *)b + T->have, need - T->have, T->line)) <= 0) return r;
		T->have += r;
	}
	T->have = 0; n = need - 5; type = b[0]; T->data = b + 5;
	if (type == 20) { if (n != 1 || b[5] != 1 || !T->hs || ++T->ccs > 2) return T->why = "an unexpected message", -1; goto again; }	/* a relic, allowed during the handshake only; not by calling itself, which a server could do without end */
	if (!T->plain && type == 23) {
		if (n < 17) return T->why = "a record is too short", -1;
		n -= 16; nonce_(&T->in, nonce);
		if (T->aes) { gcm(&T->in, nonce, b + 5, n, b, 0, tag); if (memcmp(tag, b + 5 + n, 16)) n = 0; } else { crypto_aead_init_ietf(&a, T->in.key, nonce); if (crypto_aead_read(&a, b + 5, b + 5 + n, b, 5, b + 5, n)) n = 0; }
		T->in.seq++; if (!n) return T->why = "data was changed on the way", -1;
		while (n && !b[4 + n]) n--;
		if (!n) return -1;
		type = b[5 + --n];
	} else if (!T->plain) return T->why = "unencrypted data", -1;
	if (type == 21) { if (n > 1 && b[6]) { u8 c = b[6]; T->why = c == 40 || c == 70 || c == 71 ? "the server has no TLS 1.3 with X25519" : c == 112 ? "the server does not know this name" : "the server ended the connection"; } T->over = 1; return -1; }
	T->left = n; return type;
}
static u8 *message(u32 *n)	/* the next handshake message, with its 4 bytes in front */
{
	int t, idle = 0; u32 l;
	T->nhs -= T->used; memmove(T->hs, T->hs + T->used, T->nhs); T->used = 0;
	for (;;) {
		if (T->nhs >= 4) { l = 4 + (T->hs[1] << 16 | T->hs[2] << 8 | T->hs[3]); if (l > NHS) { T->why = "the certificates are too long"; return NULL; } if (T->nhs >= l) { *n = l; T->used = l; return T->hs; } }
		if ((t = record()) == 0) { if (++idle > 75) { T->why = "the server does not answer"; return NULL; } continue; }
		if (t != 22 || T->nhs + T->left > NHS) { if (!T->why) T->why = "this is not TLS 1.3"; return NULL; }
		memcpy(T->hs + T->nhs, T->data, T->left); T->nhs += T->left;
	}
}
static u8 *ext(u8 *p, int id, u32 n) { p[0] = id >> 8; p[1] = id; p[2] = n >> 8; p[3] = n; return p + 4; }
static int handshake(const char *host, int check)
{
	u8 *b = T->hs, *p, *l, *e, sk[32], pk[32], h[32], early[32], master[32], z[32] = { 0 }, rnd[36]; char hx[72]; u32 n, i, k = strlen(host); struct key key = { 0 }; struct hash empty; const char *w = NULL;
	if (pico("newkey", hx, 65) < 64) return T->why = "no random numbers", -1;	/* from the hardware */
	for (i = 0; i < 32; i++) sk[i] = (hx[2 * i] - (hx[2 * i] > '9' ? 87 : 48)) << 4 | (hx[2 * i + 1] - (hx[2 * i + 1] > '9' ? 87 : 48));
	{ int fd = sys(NR_open, "/dev/urandom", 0, 0); sys(NR_read, fd, rnd, 32); sys(NR_close, fd); }
	for (i = 0; i < 32; i++) sk[i] ^= rnd[i];
	hmac(rnd, sk, "client random", 13); crypto_x25519_public_key(pk, sk);
	p = b + 4; *p++ = 3; *p++ = 3; memcpy(p, rnd, 32); p += 32; *p++ = 32; hmac(p, sk, "session", 7); p += 32;
	*p++ = 0; *p++ = 4; *p++ = 0x13; *p++ = 3; *p++ = 0x13; *p++ = 1; *p++ = 1; *p++ = 0; l = p; p += 2;
	if (host[0] < '0' || host[0] > '9') { p = ext(p, 0, k + 5); *p++ = 0; *p++ = k + 3; *p++ = 0; *p++ = 0; *p++ = k; memcpy(p, host, k); p += k; }
	p = ext(p, 10, 4); memcpy(p, "\0\2\0\x1d", 4); p += 4;
	p = ext(p, 13, 18); memcpy(p, "\0\20\4\3\5\3\10\4\10\5\10\6\4\1\5\1\6\1", 18); p += 18;
	p = ext(p, 43, 3); memcpy(p, "\2\3\4", 3); p += 3;
	p = ext(p, 51, 38); memcpy(p, "\0\x24\0\x1d\0\x20", 6); memcpy(p + 6, pk, 32); p += 38;
	n = p - l - 2; l[0] = n >> 8; l[1] = n; n = p - b; b[0] = 1; b[1] = 0; b[2] = (n - 4) >> 8; b[3] = n - 4;
	hinit(&T->log); hadd(&T->log, b, n); T->plain = 1; if (send_(22, b, n)) return -1;
	/* ServerHello */
	T->nhs = T->used = 0; if (!(b = message(&n))) return -1;
	e = b + n; if (b[0] != 2 || n < 44) return T->why = "this is not TLS 1.3", -1;
	hash_of(h, 32, (const u8 *)"HelloRetryRequest", 17); if (!memcmp(b + 6, h, 32)) return T->why = "the server has no X25519", -1;
	p = b + 38; p += 1 + *p; if (e - p < 5 || p[0] != 0x13 || (p[1] != 1 && p[1] != 3)) return T->why = "the server has no TLS 1.3", -1;
	T->aes = p[1] == 1; p += 5; for (i = 0, l = NULL; e - p >= 4; p += 4 + n) { n = p[2] << 8 | p[3]; if ((u32)(e - p - 4) < n) break; if (p[1] == 43 && n == 2 && p[4] == 3 && p[5] == 4) i = 1; if (p[1] == 51 && n == 36 && p[5] == 0x1d) l = p + 8; }
	if (!i || !l) return T->why = "the server has no TLS 1.3", -1;
	hadd(&T->log, b, T->used); crypto_x25519(h, sk, l); if (!memcmp(h, z, 32)) return -1;
	hmac(early, z, z, 32); hinit(&empty); hend(&empty, rnd); expand(early, 32, early, "derived", rnd, 32); hmac(early, early, h, 32);
	memset(sk, 0, 32); logged(h); expand(T->out.secret, 32, early, "c hs traffic", h, 32); expand(T->in.secret, 32, early, "s hs traffic", h, 32);
	expand(master, 32, early, "derived", rnd, 32); hmac(master, master, z, 32);
	keys(&T->in); keys(&T->out); T->plain = 0;
	/* EncryptedExtensions, Certificate, CertificateVerify, Finished */
	for (;;) {
		u8 th[32]; if (!(b = message(&n))) return -1;
		logged(th);
		if (b[0] == 20) { u8 f[32]; expand(f, 32, T->in.secret, "finished", NULL, 0); hmac(f, f, th, 32); if (n != 36 || memcmp(f, b + 4, 32) || !key.d) return T->why = "the handshake was tampered with", -1; if (T->bad != 2) return T->why = "the server did not prove its identity", -1; hadd(&T->log, b, n); break; }
		if (b[0] == 13) return T->why = "the server wants a certificate from you", -1;
		if (b[0] == 11) {
			if (T->bad) return -1;
			w = chain(b + 4, n - 4, host, check, &key); if (w) return T->why = w, -1;
			if (!key.type || key.n > 512) return T->why = "the server's key is of a kind that is not supported", -1;
			memmove(T->num[4], key.d, key.n); key.d = (u8 *)T->num[4]; T->bad = 1;
		}
		if (b[0] == 15) {
			u8 m[130]; int a = n > 8 ? b[4] << 8 | b[5] : 0, ok = 0; u32 ns = b[6] << 8 | b[7]; if (T->bad != 1 || ns != n - 8) return -1;
			memset(m, 32, 64); memcpy(m + 64, "TLS 1.3, server CertificateVerify", 34); memcpy(m + 98, th, 32); i = a == 0x403 || a == 0x804 ? 32 : a == 0x805 || a == 0x503 ? 48 : a == 0x806 ? 64 : 0;
			if (i) { hash_of(m, i, m, 130); ok = (a == 0x403 && key.type == 2) || (a == 0x503 && key.type == 3) ? ecdsa(&key, m, i, b + 8, ns) : a >> 8 == 8 && key.type == 1 ? rsa_pss(&key, m, i, b + 8, ns) : 0; }
			if (!ok) return T->why = "the server did not prove its identity", -1;
			T->bad = 2;
		}
		hadd(&T->log, b, n);
	}
	logged(h); { u8 f[36] = { 20, 0, 0, 32 }; expand(f + 4, 32, T->out.secret, "finished", NULL, 0); { u8 th[32]; logged(th); hmac(f + 4, f + 4, th, 32); } if (send_(22, f, 36)) return -1; }
	expand(T->out.secret, 32, master, "c ap traffic", h, 32); expand(T->in.secret, 32, master, "s ap traffic", h, 32); keys(&T->in); keys(&T->out);
	T->left = 0; T->nhs = T->used = 0; return 0;
}
int tls_open(int fd, const char *line, const char *host, int check)	/* 0, or -1 with tls_why() */
{
	long r = sys(NR_mmap2, 0, sizeof *T, 3, 0x22, -1, 0), a, b; if (BADPTR(r)) return why_ = "not enough memory", -1;	/* in three pieces, which are easier to find */
	a = sys(NR_mmap2, 0, 4096, 3, 0x22, -1, 0); b = sys(NR_mmap2, 0, NHS, 3, 0x22, -1, 0);
	T = (struct tls *)r; T->room = 4096; T->rec = BADPTR(a) ? NULL : (u8 *)a; T->hs = BADPTR(b) ? NULL : (u8 *)b; if (!T->rec || !T->hs) { T->plain = T->over = 1; tls_close(); return why_ = "not enough memory", -1; } T->fd = fd; memcpy(T->line, line, 8); r = handshake(host, check); if (r) { why_ = T->why ? T->why : "the connection ended"; tls_close(); } else sys(NR_munmap, T->hs, NHS), T->hs = NULL; return r;
}
const char *tls_why(void) { return why_; }
int tls_on(void) { return !!T; }
void tls_close(void) { if (T) { if (!T->plain && !T->over) send_(21, "\1", 2); memset(&T->in, 0, 2 * sizeof T->in); if (T->rec) sys(NR_munmap, T->rec, T->room); if (T->hs) sys(NR_munmap, T->hs, NHS); sys(NR_munmap, T, sizeof *T); T = NULL; } }
int tls_say(const char *d, u32 n) { while (n) { u32 k = n < 1000 ? n : 1000; if (send_(23, d, k)) return -1; d += k; n -= k; } return 0; }
long tls_hear(char *d, u32 n)
{
	int t;
	while (!T->left) {
		if ((t = record()) <= 0) { if (t < 0 && T->why) bad(T->why); return t; }
		if (t == 22) { if (T->left == 5 && T->data[0] == 24) { expand(T->in.secret, 32, T->in.secret, "traffic upd", NULL, 0); keys(&T->in); if (T->data[4]) { send_(22, "\x18\0\0\1", 5); expand(T->out.secret, 32, T->out.secret, "traffic upd", NULL, 0); keys(&T->out); } } T->left = 0; }	/* new keys; tickets are not used */
		else if (t != 23) return -1;
	}
	if (n > T->left) n = T->left;
	memcpy(d, T->data, n); T->data += n; T->left -= n; return n;
}
#include "sshc.c"
#include "folder.c"
