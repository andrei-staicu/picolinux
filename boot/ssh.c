#include <string.h>
#include "ssh.h"
#include "crypto/monocypher.h"
#include "crypto/monocypher-ed25519.h"

/* ---- SHA-256 ---- */
static const uint32_t K[64] = {
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void block(struct sha256 *s, const uint8_t *p)
{
	uint32_t w[16], v[8], t, u; int i;
	for (i = 0; i < 16; i++) w[i] = rd32(p + 4 * i);
	memcpy(v, s->h, 32);
	for (i = 0; i < 64; i++) {
		if (i > 15) { uint32_t a = w[(i + 1) & 15], b = w[(i + 14) & 15];
			w[i & 15] += (ROR(a, 7) ^ ROR(a, 18) ^ a >> 3) + w[(i + 9) & 15] + (ROR(b, 17) ^ ROR(b, 19) ^ b >> 10); }
		t = v[7] + (ROR(v[4], 6) ^ ROR(v[4], 11) ^ ROR(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i & 15];
		u = (ROR(v[0], 2) ^ ROR(v[0], 13) ^ ROR(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
		v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + t; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = t + u;
	}
	for (i = 0; i < 8; i++) s->h[i] += v[i];
}
void sha256_init(struct sha256 *s)
{
	static const uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
	memcpy(s->h, h, 32); s->n = 0;
}
void sha256_add(struct sha256 *s, const void *d, size_t n)
{
	const uint8_t *p = d; size_t o = s->n & 63, k;
	s->n += n;
	while (n) { k = 64 - o < n ? 64 - o : n; memcpy(s->b + o, p, k); p += k; n -= k; o += k; if (o == 64) block(s, s->b), o = 0; }
}
void sha256_end(struct sha256 *s, uint8_t out[32])
{
	uint8_t z[8]; uint64_t bits = s->n * 8; int i;
	wr32(z, bits >> 32); wr32(z + 4, bits);
	sha256_add(s, "\x80", 1); while ((s->n & 63) != 56) sha256_add(s, "", 1);
	sha256_add(s, z, 8);
	for (i = 0; i < 8; i++) wr32(out + 4 * i, s->h[i]);
}
/* PBKDF2-HMAC-SHA256, one block */
#define PW_ROUNDS 3000
void pw_hash(uint8_t out[32], const char *pw, size_t n, const uint8_t salt[16])
{
	struct sha256 in, ou, c; uint8_t k[64] = { 0 }, u[32]; int i, r;
	if (n > 64) { sha256_init(&c); sha256_add(&c, pw, n); sha256_end(&c, k); } else memcpy(k, pw, n);
	for (i = 0; i < 64; i++) k[i] ^= 0x36;
	sha256_init(&in); sha256_add(&in, k, 64);
	for (i = 0; i < 64; i++) k[i] ^= 0x36 ^ 0x5c;
	sha256_init(&ou); sha256_add(&ou, k, 64);
	c = in; sha256_add(&c, salt, 16); sha256_add(&c, "\0\0\0\1", 4);
	for (r = 0; r < PW_ROUNDS; r++) {
		if (r) { c = in; sha256_add(&c, u, 32); }
		sha256_end(&c, u); c = ou; sha256_add(&c, u, 32); sha256_end(&c, u);
		for (i = 0; i < 32; i++) out[i] = r ? out[i] ^ u[i] : u[i];
	}
	crypto_wipe(k, 64); crypto_wipe(&in, sizeof in); crypto_wipe(&ou, sizeof ou);
}

/* ---- packets ---- */
enum { DISCONNECT = 1, IGNORE, UNIMPLEMENTED, DEBUG, SERVICE_REQUEST, SERVICE_ACCEPT, KEXINIT = 20, NEWKEYS, ECDH_INIT = 30, ECDH_REPLY,
	AUTH_REQUEST = 50, AUTH_FAILURE, AUTH_SUCCESS, KEY_OK = 60, GLOBAL_REQUEST = 80, REQUEST_SUCCESS, REQUEST_FAILURE, CHANNEL_OPEN = 90, OPEN_CONFIRM,
	OPEN_FAILURE, WINDOW_ADJUST, CHANNEL_DATA, CHANNEL_EXT, CHANNEL_EOF, CHANNEL_CLOSE, CHANNEL_REQUEST, CHANNEL_SUCCESS, CHANNEL_FAILURE };
enum { S_VERSION, S_KEXINIT, S_ECDH, S_NEWKEYS, S_RUN };
#define IDENT "SSH-2.0-PicoLinux_1.8"

static uint8_t tx[SSH_TX]; static size_t tn;	/* one packet at a time, shared by all sessions */
static void b(uint8_t v) { if (tn < SSH_TX - 32) tx[tn++] = v; }
static void u32(uint32_t v) { b(v >> 24); b(v >> 16); b(v >> 8); b(v); }
static void raw(const void *d, size_t n) { if (tn + n <= SSH_TX - 32) memcpy(tx + tn, d, n), tn += n; }
static void str(const void *d, size_t n) { u32(n); raw(d, n); }
static void cstr(const char *s) { str(s, strlen(s)); }
static void begin(uint8_t type) { tn = 5; b(type); }

static void aead(const uint8_t key[64], uint32_t seq, uint8_t *p, size_t n, uint8_t mac[16], bool seal)
{	/* p: 4 length bytes + n body bytes; the length is (de)crypted separately */
	uint8_t nonce[8] = { 0 }, pk[32], z[32] = { 0 };
	wr32(nonce + 4, seq);
	crypto_chacha20_djb(pk, z, 32, key, nonce, 0);
	if (seal) { crypto_chacha20_djb(p, p, 4, key + 32, nonce, 0); crypto_chacha20_djb(p + 4, p + 4, n, key, nonce, 1); }
	crypto_poly1305(mac, p, n + 4, pk);
	crypto_wipe(pk, 32);
}
static void send(struct ssh *s)
{
	size_t body = tn - 5, pad, head = s->enc_out ? 1 : 5, len;
	pad = 8 - (body + head) % 8; if (pad < 4) pad += 8;
	len = 1 + body + pad;
	wr32(tx, len); tx[4] = pad;
	if (s->enc_out) ssh_rand(tx + tn, pad); else memset(tx + tn, 0, pad);
	if (s->enc_out) { aead(s->key_out, s->seq_out, tx, len, tx + 4 + len, true); len += 16; }
	s->seq_out++;
	ssh_out(s, tx, 4 + len);
}
static void bye(struct ssh *s, int code, const char *why)
{ if (!s->dead) { begin(DISCONNECT); u32(code); cstr(why); cstr(""); send(s); } s->dead = true; }

void ssh_bye(struct ssh *s, const char *why) { if (s->state == S_RUN) bye(s, 11, why); s->dead = true; }

struct rd { const uint8_t *p, *e; bool bad; };
static uint32_t g32(struct rd *r) { uint32_t v; if (r->e - r->p < 4) { r->bad = true; return 0; } v = rd32(r->p); r->p += 4; return v; }
static uint8_t g8(struct rd *r) { if (r->p >= r->e) { r->bad = true; return 0; } return *r->p++; }
static const uint8_t *gs(struct rd *r, uint32_t *n)
{ const uint8_t *q; *n = g32(r); if (r->bad || *n > (uint32_t)(r->e - r->p)) { r->bad = true; *n = 0; return r->e; } q = r->p; r->p += *n; return q; }
static bool is(const uint8_t *p, uint32_t n, const char *s) { return n == strlen(s) && !memcmp(p, s, n); }
static bool has(const uint8_t *p, uint32_t n, const char *s, bool first)
{
	uint32_t i = 0, k, l = strlen(s);
	while (i < n) { for (k = i; k < n && p[k] != ','; k++) ; if (k - i == l && !memcmp(p + i, s, l)) return true; if (first) return false; i = k + 1; }
	return false;
}
static void hs(struct sha256 *h, const void *d, uint32_t n) { uint8_t l[4]; wr32(l, n); sha256_add(h, l, 4); sha256_add(h, d, n); }

/* ---- key exchange ---- */
static void kexinit(struct ssh *s)
{
	uint8_t ck[16]; int i;
	begin(KEXINIT); ssh_rand(ck, 16); raw(ck, 16);
	cstr("curve25519-sha256,curve25519-sha256@libssh.org,kex-strict-s-v00@openssh.com");
	cstr("ssh-ed25519");
	for (i = 0; i < 2; i++) cstr("chacha20-poly1305@openssh.com");
	for (i = 0; i < 2; i++) cstr("hmac-sha2-256");
	for (i = 0; i < 2; i++) cstr("none");
	cstr(""); cstr(""); b(0); u32(0);
}
static void on_kexinit(struct ssh *s, const uint8_t *p, size_t n)
{
	struct rd r = { p + 17, p + n, n < 17 }; uint32_t l; const uint8_t *q; bool ok, g;
	q = gs(&r, &l); ok = has(q, l, "curve25519-sha256", false) || has(q, l, "curve25519-sha256@libssh.org", false);
	g = has(q, l, "curve25519-sha256", true) || has(q, l, "curve25519-sha256@libssh.org", true);
	if (!s->have_sid) s->strict = has(q, l, "kex-strict-c-v00@openssh.com", false);
	q = gs(&r, &l); ok &= has(q, l, "ssh-ed25519", false); g &= has(q, l, "ssh-ed25519", true);
	q = gs(&r, &l); ok &= has(q, l, "chacha20-poly1305@openssh.com", false);
	q = gs(&r, &l); ok &= has(q, l, "chacha20-poly1305@openssh.com", false);
	gs(&r, &l); gs(&r, &l);
	q = gs(&r, &l); ok &= has(q, l, "none", false);
	q = gs(&r, &l); ok &= has(q, l, "none", false);
	gs(&r, &l); gs(&r, &l);
	s->skip_guess = g8(&r) && !g;
	if (r.bad || !ok) { bye(s, 3, "need curve25519-sha256, ssh-ed25519, chacha20-poly1305"); return; }
}
static void versions(struct ssh *s, const uint8_t *v, size_t n)
{ sha256_init(&s->vh); hs(&s->vh, v, n); hs(&s->vh, IDENT, strlen(IDENT)); }

static void derive(uint8_t out[64], const uint8_t *k, size_t kn, const uint8_t h[32], char x, const uint8_t sid[32])
{
	struct sha256 c;
	sha256_init(&c); sha256_add(&c, k, kn); sha256_add(&c, h, 32); sha256_add(&c, &x, 1); sha256_add(&c, sid, 32); sha256_end(&c, out);
	sha256_init(&c); sha256_add(&c, k, kn); sha256_add(&c, h, 32); sha256_add(&c, out, 32); sha256_end(&c, out + 32);
}
static void on_ecdh(struct ssh *s, const uint8_t *p, size_t n)
{
	struct rd r = { p + 1, p + n, false }; uint32_t l; const uint8_t *qc = gs(&r, &l);
	uint8_t sk[32], qs[32], k[32], mk[37], h[32], sig[64], out[64], z = 0; size_t mn, i;
	if (r.bad || l != 32) { bye(s, 3, "bad key exchange"); return; }
	ssh_rand(sk, 32);
	crypto_x25519_public_key(qs, sk); crypto_x25519(k, sk, qc); crypto_wipe(sk, 32);
	for (i = 0; i < 32; i++) z |= k[i];
	if (!z) { bye(s, 3, "bad key exchange"); return; }
	for (i = 0; i < 32 && !k[i]; i++) ;		/* mpint: strip zeros, keep it positive */
	mn = 0; if (k[i] & 0x80) mk[4] = 0, mn = 1;
	memcpy(mk + 4 + mn, k + i, 32 - i); mn += 32 - i; wr32(mk, mn); mn += 4;
	begin(ECDH_REPLY); u32(4 + 11 + 4 + 32); cstr("ssh-ed25519"); str(ssh_host_pub, 32);
	sha256_add(&s->kh, tx + 6, 4 + 51);
	hs(&s->kh, qc, 32); hs(&s->kh, qs, 32); sha256_add(&s->kh, mk, mn); sha256_end(&s->kh, h);
	if (!s->have_sid) memcpy(s->sid, h, 32), s->have_sid = true;
	crypto_ed25519_sign(sig, ssh_host_key, h, 32);
	str(qs, 32); u32(4 + 11 + 4 + 64); cstr("ssh-ed25519"); str(sig, 64); send(s);
	derive(s->next_in, mk, mn, h, 'C', s->sid); derive(out, mk, mn, h, 'D', s->sid);
	crypto_wipe(k, 32); crypto_wipe(mk, sizeof mk);
	begin(NEWKEYS); send(s);
	memcpy(s->key_out, out, 64); crypto_wipe(out, 64); s->enc_out = true; if (s->strict) s->seq_out = 0;
	s->state = S_NEWKEYS;
}

/* ---- login and channel ---- */
static void auth_fail(struct ssh *s) { begin(AUTH_FAILURE); cstr(ssh_methods()); b(0); send(s); }
static void auth_ok(struct ssh *s, int how) { s->authed = true; ssh_login(s, how); begin(AUTH_SUCCESS); send(s); }
static void auth_wrong(struct ssh *s) { s->tries++; ssh_login(s, 0); s->fail_due = true; s->fail_at = ssh_ms() + 1500; }	/* slow guessing down */
static bool signed_by(const uint8_t key[32], const uint8_t sig[64], const struct ssh *s, const uint8_t *d, size_t n)
{	/* the signature covers the session id, so it is worth nothing in another session */
	crypto_sha512_ctx c; uint8_t h[64], l[4];
	wr32(l, 32); crypto_sha512_init(&c);
	crypto_sha512_update(&c, sig, 32); crypto_sha512_update(&c, key, 32);
	crypto_sha512_update(&c, l, 4); crypto_sha512_update(&c, s->sid, 32); crypto_sha512_update(&c, d, n);
	crypto_sha512_final(&c, h); crypto_eddsa_reduce(h, h);
	return !crypto_eddsa_check_equation(sig, key, h);
}
#define HEAD "\0\0\0\x0bssh-ed25519\0\0\0"
static void on_key(struct ssh *s, const uint8_t *p, struct rd *r)
{
	bool has_sig = g8(r); uint32_t al, kl, gl; const uint8_t *a = gs(r, &al), *k = gs(r, &kl), *end = r->p, *g;
	if (r->bad || !is(a, al, "ssh-ed25519") || kl != 51 || memcmp(k, HEAD "\x20", 19) || !ssh_check_key(k + 19)) {
		if (++s->offers > 20) bye(s, 2, "too many keys"); else auth_fail(s);
		return;
	}
	if (!has_sig) { begin(KEY_OK); str(a, al); str(k, kl); send(s); return; }
	g = gs(r, &gl);
	if (!r->bad && gl == 83 && !memcmp(g, HEAD "\x40", 19) && signed_by(k + 19, g + 19, s, p, end - p)) s->only = ssh_only(k + 19), auth_ok(s, '0' + ssh_check_key(k + 19)); else auth_wrong(s);
}
static void on_auth(struct ssh *s, const uint8_t *p, size_t n)
{
	struct rd r = { p + 1, p + n, false }; uint32_t ul, sl, ml, pl; const uint8_t *svc, *m, *pw;
	gs(&r, &ul); svc = gs(&r, &sl); m = gs(&r, &ml);
	if (r.bad || !is(svc, sl, "ssh-connection")) { bye(s, 2, "bad login request"); return; }
	if (s->authed) return;
	if (is(m, ml, "password")) {
		if (g8(&r)) { auth_fail(s); return; }
		if (ssh_wait(s)) { bye(s, 2, "too many wrong passwords, wait a little"); return; }
		pw = gs(&r, &pl);
		if (!r.bad && ssh_check_pw(pw, pl)) auth_ok(s, 'p'); else auth_wrong(s);
		return;
	}
	if (is(m, ml, "publickey")) { on_key(s, p, &r); return; }
	auth_fail(s);
}
static void on_request(struct ssh *s, const uint8_t *p, size_t n)
{
	struct rd r = { p + 1, p + n, false }; uint32_t l, k; const uint8_t *t, *c; bool want, ok = false;
	g32(&r); t = gs(&r, &l); want = g8(&r);
	if (s->only) {		/* whatever was asked for, the command of the key runs */
		if (!s->started && (is(t, l, "shell") || is(t, l, "exec") || is(t, l, "subsystem"))) ok = s->started = true;
		if (want) { begin(ok ? CHANNEL_SUCCESS : CHANNEL_FAILURE); u32(s->peer_chan); send(s); }
		if (ok) { char only[] = "sshkey run 0"; only[11] += s->only; ch_start(s, only, 12); }
		return;
	}
	if (is(t, l, "pty-req")) { gs(&r, &k); l = g32(&r); k = g32(&r); s->pty = ok = !r.bad; ch_size(s, l, k); l = 7; }
	else if (is(t, l, "shell") && !s->started) { ok = s->started = true; }
	else if (is(t, l, "exec") && !s->started) { c = gs(&r, &k); if (!r.bad && k && k < 600) { ok = s->started = true; } }
	else if (is(t, l, "subsystem") && !s->started) { c = gs(&r, &k); if (is(c, k, "sftp")) { ok = s->started = true; } }
	else if (is(t, l, "window-change")) { uint32_t w = g32(&r), h = g32(&r); if (!r.bad) ch_size(s, w, h); ok = true; }
	if (want) { begin(ok ? CHANNEL_SUCCESS : CHANNEL_FAILURE); u32(s->peer_chan); send(s); }
	if (ok && is(t, l, "shell")) ch_start(s, NULL, 0);
	if (ok && is(t, l, "exec")) ch_start(s, (const char *)c, k);
	if (ok && is(t, l, "subsystem")) ch_start(s, "sftp-server", 11);
}
/* Input for the program: into the ring, and what has no place there waits at the end of rx. The window counts both, so every byte that
 * the client may send has a place of its own, and a program that does not listen takes nothing from the others. */
static void pass_on(struct ssh *s)
{
	size_t n = ch_room(s);
	if (s->closing || s->sent_close || ch_exit(s) >= 0) s->hold_n = 0;	/* nobody will read it */
	if (n > s->hold_n) n = s->hold_n;
	if (!n) return;
	ch_put(s, s->rx + s->hold_at, n); s->hold_at += n; s->hold_n -= n;
}
static void take(struct ssh *s, const uint8_t *q, uint32_t l)
{
	uint32_t n;
	if (s->closing) return;
	pass_on(s); n = s->hold_n ? 0 : ch_room(s); if (n > l) n = l;
	ch_put(s, q, n); q += n; l -= n; if (!l) return;
	if (s->hold_n) memmove(s->rx + HOLD, s->rx + s->hold_at, s->hold_n);
	s->hold_at = HOLD; if (s->hold_n + l > SSH_RX - HOLD) { bye(s, 2, "window exceeded"); return; }
	memcpy(s->rx + HOLD + s->hold_n, q, l); s->hold_n += l;
}
static void on_packet(struct ssh *s, const uint8_t *p, size_t n)
{
	struct rd r = { p + 1, p + n, false }; uint32_t l, id; const uint8_t *q;
	if (!n) { bye(s, 2, "empty packet"); return; }
	if (p[0] == DISCONNECT) { s->dead = true; return; }
	if (s->strict && !s->enc_in && p[0] != KEXINIT && p[0] != ECDH_INIT && p[0] != NEWKEYS) { bye(s, 2, "strict key exchange violated"); return; }
	if (p[0] == IGNORE || p[0] == DEBUG || p[0] == UNIMPLEMENTED) return;
	if (p[0] == KEXINIT && (s->state == S_KEXINIT || s->state == S_RUN)) {
		on_kexinit(s, p, n);
		if (s->dead) return;
		s->kh = s->vh; hs(&s->kh, p, n);
		kexinit(s); hs(&s->kh, tx + 5, tn - 5);
		send(s); s->state = S_ECDH;
		return;
	}
	if (p[0] == ECDH_INIT && s->state == S_ECDH) { if (s->skip_guess) { s->skip_guess = false; return; } on_ecdh(s, p, n); return; }
	if (p[0] == NEWKEYS && s->state == S_NEWKEYS) {
		memcpy(s->key_in, s->next_in, 64); s->enc_in = true; if (s->strict) s->seq_in = 0;
		crypto_wipe(s->next_in, 64); s->state = S_RUN; return;
	}
	if (s->state != S_RUN || !s->enc_in) { bye(s, 2, "unexpected message"); return; }
	switch (p[0]) {
	case SERVICE_REQUEST:
		q = gs(&r, &l); if (!is(q, l, "ssh-userauth")) { bye(s, 7, "no such service"); return; }
		begin(SERVICE_ACCEPT); str(q, l); send(s); return;
	case AUTH_REQUEST: on_auth(s, p, n); return;
	}
	if (!s->authed) { bye(s, 2, "log in first"); return; }
	switch (p[0]) {
	case GLOBAL_REQUEST: gs(&r, &l); if (g8(&r)) { begin(REQUEST_FAILURE); send(s); } return;
	case CHANNEL_OPEN:
		q = gs(&r, &l); id = g32(&r);
		if (r.bad || s->chan || !is(q, l, "session")) { begin(OPEN_FAILURE); u32(id); u32(1); cstr("one session per connection"); cstr(""); send(s); return; }
		s->peer_chan = id; s->peer_win = g32(&r); s->peer_max = g32(&r); s->chan = true; s->my_win = ch_room(s);
		begin(OPEN_CONFIRM); u32(id); u32(0); u32(s->my_win); u32(1000); send(s); return;
	}
	if (!s->chan) { begin(UNIMPLEMENTED); u32(s->seq_in - 1); send(s); return; }
	switch (p[0]) {
	case WINDOW_ADJUST: g32(&r); s->peer_win += g32(&r); return;
	case CHANNEL_DATA: g32(&r); q = gs(&r, &l); if (r.bad || l > s->my_win) { bye(s, 2, "window exceeded"); return; } s->my_win -= l; take(s, q, l); return;
	case CHANNEL_EXT: return;
	case CHANNEL_EOF: s->eof_in = true; return;
	case CHANNEL_CLOSE: s->got_close = true; if (!s->sent_close) { s->sent_close = true; begin(CHANNEL_CLOSE); u32(s->peer_chan); send(s); } s->dead = true; return;
	case CHANNEL_REQUEST: on_request(s, p, n); return;
	}
	begin(UNIMPLEMENTED); u32(s->seq_in - 1); send(s);
}

size_t ssh_refusal(const char *why, const uint8_t **p)
{
	size_t n = strlen(IDENT) + 2, len, pad; uint8_t *q = tx + n;
	begin(DISCONNECT); u32(12); cstr(why); cstr(""); pad = 8 - tn % 8; if (pad < 4) pad += 8; memset(tx + tn, 0, pad); len = tn - 4 + pad; wr32(tx, len); tx[4] = pad;
	memmove(q, tx, 4 + len); memcpy(tx, IDENT "\r\n", n); *p = tx; return n + 4 + len;
}
void ssh_open(struct ssh *s, int slot)
{
	memset(s, 0, sizeof *s); s->slot = slot; s->born = ssh_ms();
	ssh_out(s, IDENT "\r\n", strlen(IDENT) + 2);
}
size_t ssh_input(struct ssh *s, const uint8_t *d, size_t n)
{
	size_t used = 0;
	while (used < n && !s->dead && !s->fail_due && ssh_room(s) >= 400) {
		if (s->state == S_VERSION) {
			uint8_t c = d[used++];
			if (c != '\n') { if (s->rlen >= 255) { s->dead = true; break; } s->rx[s->rlen++] = c; continue; }
			if (s->rlen && s->rx[s->rlen - 1] == '\r') s->rlen--;
			if (s->rlen < 8 || memcmp(s->rx, "SSH-2.0-", 8)) { s->dead = true; break; }
			versions(s, s->rx, s->rlen); s->state = S_KEXINIT; s->rlen = 0; s->need = 4; continue;
		}
		if (s->rlen < s->need) {
			size_t k = s->need - s->rlen; if (k > n - used) k = n - used;
			memcpy(s->rx + s->rlen, d + used, k); s->rlen += k; used += k;
			if (s->rlen < s->need) break;
		}
		if (!s->len_ok) {
			uint8_t lb[4], nonce[8] = { 0 }; uint32_t len;
			wr32(nonce + 4, s->seq_in); memcpy(lb, s->rx, 4);
			if (s->enc_in) crypto_chacha20_djb(lb, lb, 4, s->key_in + 32, nonce, 0);
			len = rd32(lb);
			if (len < 5 || len > SSH_RX - 20 || (len + (s->enc_in ? 0 : 4)) % 8) { bye(s, 2, "bad packet length"); break; }
			s->need = 4 + len + (s->enc_in ? 16 : 0); s->len_ok = true;
			if (s->need > HOLD && s->hold_n) { s->need = 4; s->len_ok = false; break; }	/* a rare large one, as for new keys: it needs all of rx */
			continue;
		}
		{
			uint32_t len = s->need - 4 - (s->enc_in ? 16 : 0), pad; uint8_t mac[16], nonce[8] = { 0 };
			if (s->enc_in) {
				aead(s->key_in, s->seq_in, s->rx, len, mac, false);
				if (crypto_verify16(mac, s->rx + 4 + len)) { bye(s, 5, "corrupted packet"); break; }
				wr32(nonce + 4, s->seq_in); crypto_chacha20_djb(s->rx + 4, s->rx + 4, len, s->key_in, nonce, 1);
			}
			s->seq_in++; pad = s->rx[4];
			s->rlen = 0; s->need = 4; s->len_ok = false;
			if (pad < 4 || pad + 1 > len) { bye(s, 2, "bad padding"); break; }
			on_packet(s, s->rx + 5, len - 1 - pad);
		}
	}
	return used;
}
void ssh_poll(struct ssh *s)
{
	size_t n, room; int st;
	if (s->dead) return;
	if (!s->authed && ssh_ms() - s->born > 60000) { bye(s, 2, "login timeout"); return; }
	if (s->fail_due && (int32_t)(ssh_ms() - s->fail_at) >= 0) {
		s->fail_due = false; if (s->tries >= 4) { bye(s, 2, "too many attempts"); return; } auth_fail(s);
	}
	pass_on(s);
	if (!s->started || s->state != S_RUN || s->sent_close || (room = ssh_room(s)) < 420) return;
	/* give the client back the room the shell has freed */
	n = ch_room(s) + (ch_runs(s) ? SSH_RX - HOLD - s->hold_n : 0);
	if (n > s->my_win && (n - s->my_win >= 512 || !s->my_win)) { begin(WINDOW_ADJUST); u32(s->peer_chan); u32(n - s->my_win); send(s); s->my_win = n; }
	st = ch_exit(s);
	room = room - 120 < SSH_CHUNK ? room - 120 : SSH_CHUNK; n = s->peer_win < room ? s->peer_win : room; if (n > s->peer_max) n = s->peer_max;
	if (n) {
		size_t got = ch_get(s, tx + 5 + 9, n);
		if (got) { begin(CHANNEL_DATA); u32(s->peer_chan); u32(got); tn += got; s->peer_win -= got; send(s); return; }
	} else return;
	if (st >= 0) {
		begin(CHANNEL_REQUEST); u32(s->peer_chan); cstr("exit-status"); b(0); u32(st); send(s);
		begin(CHANNEL_EOF); u32(s->peer_chan); send(s);
		begin(CHANNEL_CLOSE); u32(s->peer_chan); send(s); s->sent_close = true;
	}
}
