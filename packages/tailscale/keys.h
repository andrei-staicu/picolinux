/* What Monocypher (boot/crypto) does not have: BLAKE2s, the HKDF made of it, ChaCha20-Poly1305 in the order of RFC 8439, and NaCl's box. */
/* Room that is taken when it is first needed: a program of this kernel must lie in one piece of memory, and the smaller that is, the easier it is found. */
static void *later(unsigned n) { void *p = calloc(1, n); if (!p) { fprintf(stderr, "not enough memory\n"); exit(1); } return p; }
#define ROOM(t, b, n) static t *b; if (!b) b = later(n)
#ifndef MONO
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
#endif
static u32 get32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static void le32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static u32 getbe(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void be32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static u32 rotr(u32 v, int n) { return v >> n | v << (32 - n); }
static u32 rotl(u32 v, int n) { return v << n | v >> (32 - n); }
/* ---- BLAKE2s, RFC 7693 ---- */
struct b2s { u32 h[8], t; u32 n, size; u8 b[64]; };
static const u32 IV2S[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
static void b2s_block(struct b2s *s, u32 last)
{
	static const u8 S[10][16] = { { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 }, { 14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3 }, { 11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4 }, { 7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8 }, { 9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13 },
		{ 2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9 }, { 12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11 }, { 13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10 }, { 6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5 }, { 10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0 } };
	u32 v[16], m[16]; int i, r; for (i = 0; i < 8; i++) v[i] = s->h[i], v[i + 8] = IV2S[i]; v[12] ^= s->t; v[14] ^= last; for (i = 0; i < 16; i++) m[i] = get32(s->b + 4 * i);
	for (r = 0; r < 10; r++) for (i = 0; i < 8; i++) { int a = i & 3, b = 4 + ((i + (i > 3)) & 3), c = 8 + ((i + (i > 3) * 2) & 3), d = 12 + ((i + (i > 3) * 3) & 3);
		v[a] += v[b] + m[S[r][2 * i]]; v[d] = rotr(v[d] ^ v[a], 16); v[c] += v[d]; v[b] = rotr(v[b] ^ v[c], 12); v[a] += v[b] + m[S[r][2 * i + 1]]; v[d] = rotr(v[d] ^ v[a], 8); v[c] += v[d]; v[b] = rotr(v[b] ^ v[c], 7); }
	for (i = 0; i < 8; i++) s->h[i] ^= v[i] ^ v[i + 8];
}
static void b2s_add(struct b2s *s, const void *d, u32 n) { const u8 *p = d; while (n--) { if (s->n == 64) s->t += 64, b2s_block(s, 0), s->n = 0; s->b[s->n++] = *p++; } }
static void b2s_init(struct b2s *s, u32 size, const u8 *key, u32 kn) { memcpy(s->h, IV2S, 32); s->h[0] ^= 0x01010000 ^ kn << 8 ^ size; s->t = s->n = 0; s->size = size; if (kn) { memset(s->b, 0, 64); memcpy(s->b, key, kn); s->n = 64; } }
static void b2s_end(struct b2s *s, u8 *o) { u32 i; s->t += s->n; memset(s->b + s->n, 0, 64 - s->n); b2s_block(s, ~0u); for (i = 0; i < s->size; i++) o[i] = s->h[i / 4] >> 8 * (i & 3); }
static void hash2(u8 *o, const void *a, u32 n, const void *b, u32 m) { struct b2s s; b2s_init(&s, 32, NULL, 0); b2s_add(&s, a, n); b2s_add(&s, b, m); b2s_end(&s, o); }
static void mac128(u8 *o, const u8 *key, u32 kn, const void *d, u32 n) { struct b2s s; b2s_init(&s, 16, key, kn); b2s_add(&s, d, n); b2s_end(&s, o); }
static void hmac2(u8 *o, const u8 *key, const void *a, u32 n, const void *b, u32 m)	/* the key has 32 bytes */
{ struct b2s s; u8 p[64], h[32]; int i; for (i = 0; i < 64; i++) p[i] = (i < 32 ? key[i] : 0) ^ 0x36; b2s_init(&s, 32, NULL, 0); b2s_add(&s, p, 64); b2s_add(&s, a, n); b2s_add(&s, b, m); b2s_end(&s, h); for (i = 0; i < 64; i++) p[i] ^= 0x36 ^ 0x5c; b2s_init(&s, 32, NULL, 0); b2s_add(&s, p, 64); b2s_add(&s, h, 32); b2s_end(&s, o); }
static void kdf(u8 *a, u8 *b, u8 *c, const u8 *ck, const void *d, u32 n)	/* a may be ck */
{ u8 t[32], x[32]; hmac2(t, ck, d, n, "", 0); hmac2(x, t, "\1", 1, "", 0); memcpy(a, x, 32); if (b) { hmac2(x, t, x, 32, "\2", 1); memcpy(b, x, 32); if (c) hmac2(c, t, x, 32, "\3", 1); } crypto_wipe(t, 32); crypto_wipe(x, 32); }
/* ---- ChaCha20-Poly1305 ---- */
static void aead_tag(u8 *tag, const u8 *key, const u8 *nonce, const void *ad, u32 an, const u8 *c, u32 n)
{ u8 k[64] = { 0 }, l[16] = { 0 }; static const u8 z[16]; crypto_poly1305_ctx p; crypto_chacha20_ietf(k, k, 64, key, nonce, 0); crypto_poly1305_init(&p, k); crypto_poly1305_update(&p, ad, an); crypto_poly1305_update(&p, z, -an & 15); crypto_poly1305_update(&p, c, n); crypto_poly1305_update(&p, z, -n & 15); le32(l, an); le32(l + 8, n); crypto_poly1305_update(&p, l, 16); crypto_poly1305_final(&p, tag); crypto_wipe(k, 64); }
static void seal(u8 *o, const u8 *key, const u8 *nonce, const void *ad, u32 an, const void *d, u32 n) { crypto_chacha20_ietf(o, d, n, key, nonce, 1); aead_tag(o + n, key, nonce, ad, an, o, n); }
static int unseal(u8 *o, const u8 *key, const u8 *nonce, const void *ad, u32 an, const u8 *c, u32 n)	/* n with the 16 of the tag; 0: right */
{ u8 t[16]; if (n < 16) return -1; n -= 16; aead_tag(t, key, nonce, ad, an, c, n); if (crypto_verify16(t, c + n)) return -1; crypto_chacha20_ietf(o, c, n, key, nonce, 1); return 0; }
/* ---- NaCl's box: X25519, XSalsa20, Poly1305 ---- */
static void salsa(u32 *x) { int i; for (i = 0; i < 10; i++) {
	#define QR(a, b, c, d) x[b] ^= rotl(x[a] + x[d], 7), x[c] ^= rotl(x[b] + x[a], 9), x[d] ^= rotl(x[c] + x[b], 13), x[a] ^= rotl(x[d] + x[c], 18)
	QR(0, 4, 8, 12); QR(5, 9, 13, 1); QR(10, 14, 2, 6); QR(15, 3, 7, 11); QR(0, 1, 2, 3); QR(5, 6, 7, 4); QR(10, 11, 8, 9); QR(15, 12, 13, 14); } }
static void salsa_in(u32 *x, const u8 *key, const u8 *in) { int i; static const u32 C[4] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 }; for (i = 0; i < 4; i++) x[5 * i] = C[i], x[1 + i] = get32(key + 4 * i), x[11 + i] = get32(key + 16 + 4 * i), x[6 + i] = get32(in + 4 * i); }
static void hsalsa(u8 *o, const u8 *key, const u8 *in) { static const u8 at[8] = { 0, 5, 10, 15, 6, 7, 8, 9 }; u32 x[16]; int i; salsa_in(x, key, in); salsa(x); for (i = 0; i < 8; i++) le32(o + 4 * i, x[at[i]]); }
static void box_key(u8 *k, const u8 *secret, const u8 *pub) { static const u8 z[16]; u8 s[32]; crypto_x25519(s, secret, pub); hsalsa(k, s, z); crypto_wipe(s, 32); }
static void box_(const u8 *k, const u8 *nonce, u8 *d, u32 n, u8 *tag, int open)	/* in place; the tag of what is sealed */
{
	u8 sub[32], in[16], first[32], b[64]; u32 x[16], y[16], i, j, at = 32, ctr; hsalsa(sub, k, nonce); memcpy(in, nonce + 16, 8);
	for (ctr = 0, i = 0;; ctr++) {
		le32(in + 8, ctr); le32(in + 12, 0); salsa_in(x, sub, in); memcpy(y, x, 64); salsa(x); for (j = 0; j < 16; j++) le32(b + 4 * j, x[j] + y[j]);
		if (!ctr) { memcpy(first, b, 32); if (open) crypto_poly1305(tag, d, n, first); } for (j = at; j < 64 && i < n; j++) d[i++] ^= b[j]; at = 0; if (i >= n) break;
	}
	if (!open) crypto_poly1305(tag, d, n, first);
}
static void box_seal(const u8 *k, const u8 *nonce, u8 *o, const void *d, u32 n) { memmove(o + 16, d, n); box_(k, nonce, o + 16, n, o, 0); }	/* o: tag and n bytes */
static int box_open(const u8 *k, const u8 *nonce, u8 *d, u32 n) { u8 t[16]; if (n < 16) return -1; box_(k, nonce, d + 16, n - 16, t, 1); if (crypto_verify16(t, d)) return -1; memmove(d, d + 16, n - 16); return 0; }
