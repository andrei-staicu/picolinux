/* Feeds mutated handshakes and messages to boot/ssh.c under ASan:
 *   gcc -O1 -g -fsanitize=address,undefined -w -Iboot -o /tmp/fz test/ssh_fuzz.c boot/crypto/monocypher*.c && /tmp/fz 60000 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../boot/ssh.c"
static void ssh_fuzz_packet(struct ssh *s, uint8_t *p, size_t n) { on_packet(s, p, n); }
static long keys;
#include "../boot/crypto/monocypher-ed25519.h"
uint8_t ssh_host_key[64], ssh_host_pub[32]; static uint32_t now; static long outs;
size_t ssh_room(struct ssh *s) { return 2000; } void ssh_out(struct ssh *s, const void *d, size_t n) { volatile uint8_t x = 0; for (size_t i = 0; i < n; i++) x ^= ((uint8_t *)d)[i]; outs++; }
size_t ch_room(struct ssh *s) { return 512; } void ch_put(struct ssh *s, const uint8_t *d, size_t n) { if (n > 512) abort(); volatile uint8_t x = 0; while (n--) x ^= *d++; }
size_t ch_get(struct ssh *s, uint8_t *d, size_t m) { size_t n = rand() % 3 ? 0 : rand() % (m + 1); memset(d, 'x', n); return n; }
void ch_start(struct ssh *s, const char *c, size_t n) { if (n >= 600) abort(); } void ch_size(struct ssh *s, uint32_t c, uint32_t r) { }
int ch_exit(struct ssh *s) { return rand() % 9 ? -1 : 0; }
int ssh_only(const uint8_t *k) { return keys++ % 3 == 0; }
bool ssh_check_key(const uint8_t *k) { return rand() & 1; } const char *ssh_methods(void) { return "publickey,password"; }
bool ssh_check_pw(const uint8_t *p, size_t n) { return rand() & 1; } void ssh_login(struct ssh *s, bool good) { } bool ssh_wait(struct ssh *s) { return rand() % 9 == 0; } void ssh_rand(void *d, size_t n) { memset(d, 5, n); } uint32_t ssh_ms(void) { return now; }
static size_t pk(uint8_t *o, const uint8_t *p, size_t n) { size_t pad = 8 - (n + 5) % 8, l; if (pad < 4) pad += 8; l = 1 + n + pad; o[0] = 0; o[1] = 0; o[2] = l >> 8; o[3] = l; o[4] = pad; memcpy(o + 5, p, n); memset(o + 5 + n, 0, pad); return 4 + l; }
static size_t nl(uint8_t *o, const char *s) { size_t n = strlen(s); o[0] = o[1] = 0; o[2] = n >> 8; o[3] = n; memcpy(o + 4, s, n); return n + 4; }
int main(int c, char **v)
{
	uint8_t seed[32] = { 1 }; crypto_ed25519_key_pair(ssh_host_key, ssh_host_pub, seed); long it, N = atol(v[1]), kex = 0, run = 0;
	for (it = 0; it < N; it++) {
		static struct ssh *s; uint8_t in[8000], p[3000]; size_t n = 0, k = 0, i; s = malloc(sizeof *s); srand(it); ssh_open(s, 0);
		n += sprintf((char *)in, "SSH-2.0-fuzz\r\n");
		p[0] = 20; memset(p + 1, 1, 16); k = 17; k += nl(p + k, "curve25519-sha256,kex-strict-c-v00@openssh.com"); k += nl(p + k, "ssh-ed25519");
		for (i = 0; i < 2; i++) k += nl(p + k, "chacha20-poly1305@openssh.com"); for (i = 0; i < 2; i++) k += nl(p + k, "hmac-sha2-256"); for (i = 0; i < 2; i++) k += nl(p + k, "none"); for (i = 0; i < 2; i++) k += nl(p + k, ""); memset(p + k, 0, 5); k += 5;
		if (rand() % 3 == 0) p[rand() % k] = rand(); n += pk(in + n, p, k);
		p[0] = 30; p[1] = p[2] = p[3] = 0; p[4] = 32; memset(p + 5, 9, 32); if (rand() % 4 == 0) p[rand() % 37] = rand(); n += pk(in + n, p, 37); p[0] = 21; n += pk(in + n, p, 1);
		if (rand() % 3 == 0) for (i = rand() % 6; i; i--) in[14 + rand() % (n - 14)] = rand();
		if (rand() % 4 == 0) { static const uint32_t bad[] = { 0xfffffff4, 0xfffffffc, 0xffffffec, 0x80000004, 0x7ffffffc, 2036, 2040, 2044, 2060, 4 }; uint32_t l = bad[rand() % 10]; in[14] = l >> 24; in[15] = l >> 16; in[16] = l >> 8; in[17] = l; for (; n < 7000; n++) in[n] = rand(); }	/* lengths at the edge: one of them once wrapped round */
		for (i = 0; i < n && !s->dead; ) { size_t q = 1 + rand() % 900, u; if (q > n - i) q = n - i; uint8_t *cp = malloc(q); memcpy(cp, in + i, q); u = ssh_input(s, cp, q); free(cp); i += u; now += 700; ssh_poll(s); if (!u) break; }
		if (s->have_sid) kex++;
		/* past encryption: hand random and structured messages straight to the parser */
		if (s->enc_in && !s->dead) { s->enc_in = false; s->enc_in = true; run++;
			for (i = 0; i < 40 && !s->dead; i++) { static const uint8_t t[] = { 5, 50, 50, 80, 90, 93, 94, 96, 97, 98, 98, 98, 98, 20, 30, 21 }; size_t m = 1 + rand() % 300; uint8_t *q = malloc(m); size_t j; static const char *w[] = { "ssh-userauth", "ssh-connection", "password", "session", "shell", "exec", "pty-req", "x" };
				for (j = 0; j < m; j++) q[j] = rand() % 4 ? 0 : rand(); q[0] = t[rand() % 16]; j = 1; if (q[0] != 5 && q[0] != 50 && q[0] != 90 && q[0] != 80) j = 5; while (j + 24 < m && rand() % 5) j += nl(q + j, w[rand() % 8]), j += rand() % 2; if (i > 3) ssh_fuzz_packet(s, q, m); free(q);
				if ((i < 4 || rand() % 4 == 0) && !s->dead) {	/* a login with a key, whole or damaged */
					uint8_t w[400]; size_t z = 1, y; w[0] = 50; z += nl(w + z, "pico"); z += nl(w + z, "ssh-connection"); z += nl(w + z, "publickey"); w[z++] = rand() & 1; z += nl(w + z, "ssh-ed25519");
					memcpy(w + z, "\0\0\0\x33" HEAD "\x20", 23); z += 23; for (y = 0; y < 32; y++) w[z++] = rand(); memcpy(w + z, "\0\0\0\x53" HEAD "\x40", 23); z += 23; for (y = 0; y < 64; y++) w[z++] = rand();
					if (rand() % 3 == 0) w[rand() % z] = rand(); if (rand() % 3 == 0) z = 1 + rand() % z; q = malloc(z); memcpy(q, w, z); ssh_fuzz_packet(s, q, z); free(q); keys++;
				}
				now += 400; ssh_poll(s); } }
		free(s);
	}
	printf("%ld runs, %ld key exchanges, %ld reached the encrypted phase, %ld logins with a key\n", N, kex, run, keys);
}
