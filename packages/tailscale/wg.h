/* WireGuard, as its paper describes it (whitepaper of 2020, Noise_IKpsk2; psk() gives the shared secret, or zeros), for a few partners at a time. No cookies:
 * nothing here is ever so busy that it would ask for one. What is deciphered goes to inside(), what has to go out to outside(). */
struct pair { u8 tx[32], rx[32]; u32 ours, theirs, born; u64 sent, top, seen; u8 ok, first; };	/* first: we began, so we renew it */
struct wg {
	struct pair k[3];		/* now, before, and the next one: made by an answer of ours, used when something comes with it */
	u8 ck[32], h[32], e[32], stamp[12]; u32 idx, asked, tries;	/* the handshake that we began; the stamp of the last one of theirs */
	u32 tx, rx, want;		/* when something with data went and came; since when we wait for anything to come back */
	u8 q[1300]; u32 qn;		/* a packet that waits for the keys */
};
struct peer;
static void inside(struct peer *p, u8 *d, u32 n); static void outside(struct peer *p, const u8 *d, u32 n); static struct wg *room_for(struct peer *p); static const u8 *psk(struct peer *p);
static u8 me_s[32], me_p[32];		/* the node key */
static u32 now(void);			/* seconds, never 0 */
static void wall(void *t);		/* s64 seconds since 1970, s64 nanoseconds */
static void noise(void *d, u32 n);	/* random bytes */
static u32 next_idx = 1;
static const u8 LABEL[] = "mac1----";
static void wg_start(u8 *ck, u8 *h, const u8 *to) { static const char A[] = "Noise_IKpsk2_25519_ChaChaPoly_BLAKE2s", B[] = "WireGuard v1 zx2c4 Jason@zx2c4.com"; hash2(ck, A, 37, "", 0); hash2(h, ck, 32, B, 34); hash2(h, h, 32, to, 32); }
static void mix(u8 *ck, u8 *k, const u8 *s, const u8 *p) { u8 d[32]; crypto_x25519(d, s, p); kdf(ck, k, NULL, ck, d, 32); crypto_wipe(d, 32); }
static void mac1(u8 *m, u32 n, const u8 *to) { u8 k[32]; hash2(k, LABEL, 8, to, 32); mac128(m + n, k, 32, m, n); memset(m + n + 16, 0, 16); }
static void tai(u8 *t) { struct { long long s, ns; } c; wall(&c); be32(t, 0x40000000 + (u32)((u64)c.s >> 32)); be32(t + 4, (u32)c.s + 10); be32(t + 8, (u32)c.ns & ~0xffffffu >> 1); }
static const u8 NONE[12];
static void wg_ask(struct peer *p, struct wg *w, const u8 *them)	/* begins a handshake */
{
	u8 m[148], pub[32], k[32], t[12]; u32 t_ = now(); if (w->asked && t_ - w->asked < 5) return; w->asked = t_; w->tries++; if (!w->idx) w->idx = next_idx++ << 8 | 3; else w->idx += 1 << 20;
	wg_start(w->ck, w->h, them); noise(w->e, 32); crypto_x25519_public_key(pub, w->e); memset(m, 0, 148); m[0] = 1; le32(m + 4, w->idx); memcpy(m + 8, pub, 32);
	kdf(w->ck, NULL, NULL, w->ck, pub, 32); hash2(w->h, w->h, 32, pub, 32); mix(w->ck, k, w->e, them); seal(m + 40, k, NONE, w->h, 32, me_p, 32); hash2(w->h, w->h, 32, m + 40, 48);
	mix(w->ck, k, me_s, them); tai(t); seal(m + 88, k, NONE, w->h, 32, t, 12); hash2(w->h, w->h, 32, m + 88, 28); mac1(m, 116, them); outside(p, m, 148);
}
static void wg_data(struct peer *p, struct wg *w, struct pair *k, const u8 *d, u32 n)	/* d may be NULL: a sign of life */
{
	ROOM(u8, m, 1420); u8 nonce[12] = { 0 }; u32 l = (n + 15) & ~15u; if (l > 1380) return; le32(m, 4); le32(m + 4, k->theirs); le32(m + 8, k->sent); le32(m + 12, k->sent >> 32); memcpy(nonce + 4, m + 8, 8); k->sent++;
	memmove(m + 16, d, n); memset(m + 16 + n, 0, l - n); seal(m + 16, k->tx, nonce, "", 0, m + 16, l); outside(p, m, l + 32); w->tx = now(); if (n && !w->want) w->want = w->tx;
}
static int fresh(struct pair *k, u32 most) { return k->ok && now() - k->born < most && k->sent < ~0u; }
static void wg_send(struct peer *p, const u8 *them, const u8 *d, u32 n)
{
	struct wg *w = room_for(p); if (!w) return; if (fresh(&w->k[0], 180)) { wg_data(p, w, &w->k[0], d, n); if (w->k[0].first && !fresh(&w->k[0], 120)) wg_ask(p, w, them); return; }
	if (n <= sizeof w->q) memcpy(w->q, d, n), w->qn = n; if (!w->asked || now() - w->asked > 90) w->tries = 0; wg_ask(p, w, them);
}
static void wg_flush(struct peer *p, struct wg *w) { u32 n = w->qn; w->qn = 0; wg_data(p, w, &w->k[0], w->q, n); }
static int ours(const u8 *m, u32 n) { u8 k[32], t[16]; hash2(k, LABEL, 8, me_p, 32); mac128(t, k, 32, m, n); return !crypto_verify16(t, m + n); }
static struct peer *by_key(const u8 *k); static struct wg *wg_of(struct peer *p); static struct peer *by_idx(u32 idx, struct wg **w);
static void wg_answer(const u8 *m, struct peer *via)	/* somebody begins: 148 bytes. via: where the relay says it comes from, or NULL */
{
	u8 ck[32], h[32], k[32], them[32], t[12], e[32], pub[32], tau[32], r[92]; struct peer *p; struct wg *w; struct pair *n; static u32 second, many;
	if (!ours(m, 116)) return; if (now() != second) second = now(), many = 0; if (++many > 20) return;
	wg_start(ck, h, me_p); kdf(ck, NULL, NULL, ck, m + 8, 32); hash2(h, h, 32, m + 8, 32); mix(ck, k, me_s, m + 8); if (unseal(them, k, NONE, h, 32, m + 40, 48)) return; hash2(h, h, 32, m + 40, 48);
	if (!(p = by_key(them)) || (via && via != p)) return; mix(ck, k, me_s, them); if (unseal(t, k, NONE, h, 32, m + 88, 28)) return; hash2(h, h, 32, m + 88, 28);
	if (!(w = room_for(p)) || memcmp(t, w->stamp, 12) <= 0) return; memcpy(w->stamp, t, 12);	/* an old one, sent again by somebody */
	noise(e, 32); crypto_x25519_public_key(pub, e); memset(r, 0, 92); r[0] = 2; n = &w->k[2]; memset(n, 0, sizeof *n); n->ours = next_idx++ << 8 | 2; le32(r + 4, n->ours); memcpy(r + 8, m + 4, 4); n->theirs = get32(m + 4); memcpy(r + 12, pub, 32);
	kdf(ck, NULL, NULL, ck, pub, 32); hash2(h, h, 32, pub, 32); mix(ck, k, e, m + 8); mix(ck, k, e, them); kdf(ck, tau, k, ck, psk(p), 32); hash2(h, h, 32, tau, 32); seal(r + 44, k, NONE, h, 32, "", 0); mac1(r, 60, them);
	kdf(n->rx, n->tx, NULL, ck, "", 0); n->born = now(); n->ok = 1; crypto_wipe(e, 32); outside(p, r, 92);
}
static void wg_answered(const u8 *m)	/* 92 bytes, to what we began */
{
	struct wg *w; struct peer *p = by_idx(get32(m + 8), &w); u8 ck[32], h[32], k[32], tau[32], x[16]; struct pair *n; if (!p || !w->asked || get32(m + 8) != w->idx || !ours(m, 60)) return;
	memcpy(ck, w->ck, 32); memcpy(h, w->h, 32); kdf(ck, NULL, NULL, ck, m + 12, 32); hash2(h, h, 32, m + 12, 32); mix(ck, k, w->e, m + 12); mix(ck, k, me_s, m + 12); kdf(ck, tau, k, ck, psk(p), 32); hash2(h, h, 32, tau, 32);
	if (unseal(x, k, NONE, h, 32, m + 44, 16)) return; w->k[1] = w->k[0]; n = &w->k[0]; memset(n, 0, sizeof *n); n->ours = w->idx; n->theirs = get32(m + 4); kdf(n->tx, n->rx, NULL, ck, "", 0); n->born = now(); n->ok = n->first = 1;
	crypto_wipe(w->e, 32); w->asked = 0; w->tries = 0; w->want = 0; w->rx = now(); wg_flush(p, w);	/* the packet that waits, or nothing: it shows the other side that the keys are right */
}
static void wg_came(u8 *m, u32 n)	/* data */
{
	struct wg *w; struct peer *p = by_idx(get32(m + 4), &w); struct pair *k; int i; u64 c; u8 nonce[12] = { 0 }; if (!p || n < 32) return;
	for (i = 0, k = w->k; i < 3 && !(k->ok && k->ours == get32(m + 4)); i++, k++) ; if (i == 3 || now() - k->born > 180) return;
	memcpy(nonce + 4, m + 8, 8); c = get32(m + 8) | (u64)get32(m + 12) << 32; if (k->seen && c + 64 <= k->top) return; if (k->seen && c <= k->top && k->seen >> (k->top - c) & 1) return;
	if (unseal(m + 16, k->rx, nonce, "", 0, m + 16, n - 16)) return;
	if (!k->seen) k->top = c, k->seen = 1; else if (c > k->top) k->seen = c - k->top > 63 ? 1 : k->seen << (c - k->top) | 1, k->top = c; else k->seen |= 1ull << (k->top - c);
	if (i == 2) { w->k[1] = w->k[0]; w->k[0] = *k; k->ok = 0; w->asked = 0; if (w->qn) wg_flush(p, w); } w->want = 0;
	if (n > 32) { w->rx = now(); if (!w->tx) w->tx = 1; inside(p, m + 16, n - 32); }
}
static void wg_timer(struct peer *p, struct wg *w, const u8 *them)	/* once a second */
{
	u32 t = now(); if (w->rx && t - w->rx >= 10 && (int)(w->tx - w->rx) < 0 && fresh(&w->k[0], 180)) wg_data(p, w, &w->k[0], NULL, 0);	/* they have sent, and we had nothing to say: a sign that it came */
	if (w->want && t - w->want >= 15) w->want = 0, w->tries = 0, wg_ask(p, w, them);	/* nothing comes back */
	if (w->asked && t - w->asked >= 5) { if (w->tries < 18) wg_ask(p, w, them); else w->asked = 0, w->qn = 0; }
}
