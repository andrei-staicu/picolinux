/* Pairing, the way of Bluetooth 4.2 and newer (LE Secure Connections) with six digits that the board shows, and nothing weaker. Written from the
 * Core Specification, Vol 3 Part H; numbers go over the air lowest byte first and into the functions highest byte first. */
static u8 sbox[256]; static u8 xt(u8 x) { return x << 1 ^ (x >> 7) * 27; }
static void aes(const u8 *key, const u8 *in, u8 *out)
{
	u8 k[16], s[16], t[16], rc = 1; int i, r; if (!sbox[0]) { u8 p = 1, q = 1; do { p ^= xt(p); q ^= q << 1; q ^= q << 2; q ^= q << 4; if (q & 128) q ^= 9; u8 x = q; sbox[p] = x ^ (x << 1 | x >> 7) ^ (x << 2 | x >> 6) ^ (x << 3 | x >> 5) ^ (x << 4 | x >> 4) ^ 99; } while (p != 1); sbox[0] = 99; }
	memcpy(k, key, 16); for (i = 0; i < 16; i++) s[i] = in[i] ^ k[i];
	for (r = 1; r <= 10; r++) {
		for (i = 0; i < 16; i++) t[i] = sbox[s[(i + (i & 3) * 4) & 15]];
		if (r < 10) for (i = 0; i < 16; i += 4) { u8 a = t[i], b = t[i + 1], c = t[i + 2], d = t[i + 3], e = a ^ b ^ c ^ d; t[i] = a ^ e ^ xt(a ^ b); t[i + 1] = b ^ e ^ xt(b ^ c); t[i + 2] = c ^ e ^ xt(c ^ d); t[i + 3] = d ^ e ^ xt(d ^ a); }
		for (i = 0; i < 4; i++) k[i] ^= sbox[k[12 + ((i + 1) & 3)]]; k[0] ^= rc; rc = xt(rc); for (i = 4; i < 16; i++) k[i] ^= k[i - 4];
		for (i = 0; i < 16; i++) s[i] = t[i] ^ k[i];
	}
	memcpy(out, s, 16);
}
static void cmac(const u8 *key, const u8 *m, u32 n, u8 *out)
{
	u8 k[16] = { 0 }, x[16] = { 0 }; u32 i, last, twice_ = 1; aes(key, k, k); last = n ? (n - 1) / 16 * 16 : 0; if (!n || n % 16) twice_ = 2;
	while (twice_--) { u8 c = k[0] >> 7; for (i = 0; i < 15; i++) k[i] = k[i] << 1 | k[i + 1] >> 7; k[15] = k[15] << 1 ^ c * 0x87; }
	for (u32 a = 0; a < last; a += 16) { for (i = 0; i < 16; i++) x[i] ^= m[a + i]; aes(key, x, x); }
	for (i = 0; i < 16; i++) x[i] ^= (last + i < n ? m[last + i] : last + i == n ? 0x80 : 0) ^ k[i]; aes(key, x, out);
}
static void turn(u8 *o, const u8 *i, int n) { while (n--) *o++ = i[n]; }
static void words(u8 *o, const u32 *x) { for (int i = 0; i < 32; i++) o[i] = x[7 - i / 4] >> (24 - i % 4 * 8); }	/* highest first */
static void number(u32 *x, const u8 *le) { for (int i = 0; i < 8; i++) x[i] = le[4 * i] | le[4 * i + 1] << 8 | le[4 * i + 2] << 16 | (u32)le[4 * i + 3] << 24; }
static void f4(const u8 *u, const u8 *v, const u8 *x, u8 z, u8 *o) { u8 m[65]; memcpy(m, u, 32); memcpy(m + 32, v, 32); m[64] = z; cmac(x, m, 65, o); }
static void f5(const u8 *w, const u8 *n1, const u8 *n2, const u8 *a1, const u8 *a2, u8 *mac, u8 *ltk)
{
	static const u8 salt[16] = { 0x6c, 0x88, 0x83, 0x91, 0xaa, 0xf5, 0xa5, 0x38, 0x60, 0x37, 0x0b, 0xdb, 0x5a, 0x60, 0x83, 0xbe }; u8 t[16], m[53] = { 0, 'b', 't', 'l', 'e' };
	cmac(salt, w, 32, t); memcpy(m + 5, n1, 16); memcpy(m + 21, n2, 16); memcpy(m + 37, a1, 7); memcpy(m + 44, a2, 7); m[51] = 1; m[52] = 0; cmac(t, m, 53, mac); m[0] = 1; cmac(t, m, 53, ltk);
}
static void f6(const u8 *w, const u8 *n1, const u8 *n2, const u8 *r, const u8 *io, const u8 *a1, const u8 *a2, u8 *o) { u8 m[65]; memcpy(m, n1, 16); memcpy(m + 16, n2, 16); memcpy(m + 32, r, 16); memcpy(m + 48, io, 3); memcpy(m + 51, a1, 7); memcpy(m + 58, a2, 7); cmac(w, m, 65, o); }

/* ---- telephones that were here before ---- */
#define KNOWN "/etc/bluetooth"
#define NPHONE 4
static struct phone { u8 used, kind, addr[6], irk[16], ltk[16]; } phones[NPHONE], now_;	/* keys highest first, the address lowest first */
static int noise(void *p, int n) { int fd = open("/dev/urandom", O_RDONLY, 0), r = read(fd, p, n); close(fd); if (r != n) { fprintf(stderr, "bluetooth: no random numbers\n"); exit(1); } return 0; }
static void phones_load(void) { int fd = open(KNOWN, O_RDONLY, 0), n; if (fd < 0) return; n = read(fd, phones, sizeof phones); close(fd); if (n != sizeof phones) memset(phones, 0, sizeof phones); }
static void phones_keep(void) { int fd = open(KNOWN ".new", O_WRONLY | O_CREAT | O_TRUNC, 0600); if (fd < 0 || write(fd, phones, sizeof phones) != sizeof phones) { perror(KNOWN); if (fd >= 0) close(fd); return; } close(fd); rename(KNOWN ".new", KNOWN); }
static struct phone *phone_of(int kind, const u8 *a)	/* telephones change their address all the time; with the key that they gave it can be seen whose it is */
{
	int i; static const u8 zero[16]; for (i = 0; i < NPHONE; i++) { struct phone *p = &phones[i]; if (!p->used) continue; if ((kind & 1) == p->kind && !memcmp(a, p->addr, 6)) return p;
		if ((kind & 1) && a[5] >> 6 == 1 && memcmp(p->irk, zero, 16)) { u8 m[16] = { 0 }; turn(m + 13, a + 3, 3); aes(p->irk, m, m); if (m[13] == a[2] && m[14] == a[1] && m[15] == a[0]) return p; } } return NULL;
}
/* ---- one pairing ---- */
enum { P_NONE, P_KEY, P_CONFIRM, P_RANDOM, P_CHECK, P_KEYS, P_DONE };
static struct { u8 at, round, preq[6], pres[6], pax[32], pbx[32], dh[32], na[16], nb[16], ca[16], mac[16], ltk[16], encrypted, safe; u32 code; fe secret, x, y; } sm;
static int handle = -1; static u8 peer[7];	/* highest first, its kind in front */
static void l2cap(int channel, const u8 *d, u32 n);
static void smp_say(int op, const u8 *be, int n) { u8 b[33]; b[0] = op; turn(b + 1, be, n); l2cap(6, b, n + 1); }
static void smp_fail(int why) { u8 b[2] = { 5, why }; l2cap(6, b, 2); sm.at = P_NONE; fprintf(stderr, "bluetooth: pairing failed%s\n", why == 4 ? ": wrong digits" : why == 3 ? ": this telephone knows only an unsafe way" : ""); }
static void own(u8 *o) { o[0] = 0; turn(o + 1, me_, 6); }
static void smp(const u8 *d, u32 n)
{
	static const u8 size[] = { 0, 7, 7, 17, 17, 2, 17, 11, 17, 8, 17, 2, 65, 17, 2 }; u8 a[7], b[65], c[16], bit; fe x, y; if (!n || d[0] >= sizeof size || n != size[d[0]] || !d[0]) { if (n && d[0] != 5) smp_fail(n && d[0] < sizeof size ? 10 : 7); return; }
	own(a); bit = 0x80 | (sm.code >> sm.round & 1);
	switch (d[0]) {
	case 1:		/* the telephone asks */
		if (sm.at && sm.at != P_DONE) { smp_fail(8); return; } sm.round = 0; sm.safe = sm.encrypted ? sm.safe : 0; turn(sm.preq, d + 1, 6); memcpy(sm.preq, d + 1, 6);
		if (!(d[3] & 8) || d[1] == 0 || d[1] == 1 || d[1] == 3) { smp_fail(3); return; } if (d[4] < 16) { smp_fail(6); return; }
		b[0] = 2; b[1] = 0; b[2] = 0; b[3] = 13; b[4] = 16; b[5] = d[5] & 2; b[6] = 0; memcpy(sm.pres, b + 1, 6); sm.at = P_KEY; if (!p256_key(sm.secret, sm.x, sm.y)) { smp_fail(8); return; } words(sm.pbx, sm.x); l2cap(6, b, 7); return;
	case 12:
		if (sm.at != P_KEY) break; number(x, d + 1); number(y, d + 33); words(sm.pax, x); if (!memcmp(sm.pax, sm.pbx, 32) || !p256_times(x, y, sm.secret, x, y)) { smp_fail(11); return; } words(sm.dh, x); memset(sm.secret, 0, 32);
		do noise(&sm.code, 4), sm.code &= 0xfffff; while (sm.code >= 1000000); b[0] = 12; words(c, sm.x); turn(b + 1, sm.pbx, 32); { u8 t[32]; words(t, sm.y); turn(b + 33, t, 32); } l2cap(6, b, 65); sm.at = P_CONFIRM;
		fprintf(stderr, "bluetooth: type %06u on the telephone\n", sm.code); return;
	case 3: if (sm.at != P_CONFIRM) break; turn(sm.ca, d + 1, 16); noise(sm.nb, 16); f4(sm.pbx, sm.pax, sm.nb, bit, c); smp_say(3, c, 16); sm.at = P_RANDOM; return;
	case 4:
		if (sm.at != P_RANDOM) break; turn(sm.na, d + 1, 16); f4(sm.pax, sm.pbx, sm.na, bit, c); if (memcmp(c, sm.ca, 16)) { smp_fail(4); return; } smp_say(4, sm.nb, 16);
		if (++sm.round < 20) { sm.at = P_CONFIRM; return; } f5(sm.dh, sm.na, sm.nb, peer, a, sm.mac, sm.ltk); memset(sm.dh, 0, 32); sm.at = P_CHECK; return;
	case 13: {
		u8 r[16] = { 0 }, io[3]; if (sm.at != P_CHECK) break; r[13] = sm.code >> 16; r[14] = sm.code >> 8; r[15] = sm.code; turn(io, sm.preq, 3); f6(sm.mac, sm.na, sm.nb, r, io, peer, a, c); turn(b, d + 1, 16); if (memcmp(b, c, 16)) { smp_fail(11); return; }
		turn(io, sm.pres, 3); f6(sm.mac, sm.nb, sm.na, r, io, a, peer, c); smp_say(13, c, 16); sm.at = P_KEYS; sm.code = 0; return; }
	case 8: if (sm.at == P_DONE && sm.safe) turn(now_.irk, d + 1, 16); return;
	case 9: if (sm.at != P_DONE || !sm.safe) return; now_.kind = d[1] & 1; memcpy(now_.addr, d + 2, 6); if (sm.preq[2] & 1) goto keep; return;
	case 5: fprintf(stderr, d[1] == 4 || d[1] == 11 ? "bluetooth: pairing failed: wrong digits\n" : d[1] == 1 ? "bluetooth: no digits came\n" : "bluetooth: the telephone ended the pairing (%d)\n", d[1]); sm.at = P_NONE; return;
	default: return;
	}
	smp_fail(8); return;
keep: { int i, k = 0; struct phone *o = phone_of(now_.kind, now_.addr); if (o) k = o - phones; else { for (i = 0; i < NPHONE && phones[i].used; i++) ; k = i < NPHONE ? i : 0; if (i == NPHONE) memmove(phones, phones + 1, sizeof phones - sizeof *phones), k = NPHONE - 1; } phones[k] = now_; phones_keep(); }
}
static void smp_key(const u8 *e)	/* the chip asks for the key of this connection: handle, 8 bytes and 2 that are 0 with this kind */
{
	u8 b[18]; struct phone *p; memcpy(b, e, 2); if (sm.at == P_KEYS) turn(b + 2, sm.ltk, 16); else { u8 t[6]; turn(t, peer + 1, 6); if (!(p = phone_of(peer[0], t))) { cmd(0x201b, b, 2); return; } turn(b + 2, p->ltk, 16); } cmd(0x201a, b, 18);
}
static void smp_encrypted(int on)
{
	sm.encrypted = on; sm.safe = on; if (!on || sm.at != P_KEYS) return; sm.at = P_DONE; memset(&now_, 0, sizeof now_); now_.used = 1; memcpy(now_.ltk, sm.ltk, 16); now_.kind = peer[0]; turn(now_.addr, peer + 1, 6); fprintf(stderr, "bluetooth: paired\n");
	if (!(sm.pres[4] & 2) && sm.preq[2] & 1 && !(peer[0] && peer[1] >> 6 != 3)) { int i; struct phone *o = phone_of(now_.kind, now_.addr); for (i = 0; i < NPHONE - 1 && phones[i].used; i++) ; *(o ? o : &phones[i]) = now_; phones_keep(); }	/* it gives no key for its addresses, so this one stays */
}
