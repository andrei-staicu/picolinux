/* Minimal SSH-2 server core: one session channel per connection, no I/O of its own.
 * curve25519-sha256, ssh-ed25519, chacha20-poly1305@openssh.com, strict kex. */
#ifndef PL_SSH_H
#define PL_SSH_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#define SSH_RX 2052		/* largest packet accepted (a client KEXINIT is ~1.6 KB); the end also holds the command, see net.c, and later input that waits */
#define HOLD 1060		/* from here on; what comes before has room for a packet of the size that the client is told */
#define SSH_TX 1100		/* largest packet sent */
#define SSH_CHUNK 1000		/* channel data per packet */

struct sha256 { uint32_t h[8]; uint64_t n; uint8_t b[64]; };
void sha256_init(struct sha256 *s); void sha256_add(struct sha256 *s, const void *d, size_t n);
void sha256_end(struct sha256 *s, uint8_t out[32]);
void pw_hash(uint8_t out[32], const char *pw, size_t n, const uint8_t salt[16]);

struct ssh {
	uint8_t slot, state, tries, offers, only;	/* only: number of a key that may do one thing */
	bool enc_in, enc_out, strict, skip_guess, have_sid, authed;
	bool chan, started, eof_in, closing, sent_close, got_close, len_ok, dead, pty, fail_due;
	uint32_t seq_in, seq_out, need, rlen;
	uint16_t hold_at, hold_n;	/* input that has no place in the ring yet lies at the end of rx */
	uint32_t peer_chan, peer_win, peer_max, my_win, fail_at, born;
	uint8_t key_in[64], key_out[64], next_in[64], sid[32];
	struct sha256 vh, kh;		/* version strings; running exchange hash */
	uint8_t rx[SSH_RX];
};
void ssh_open(struct ssh *s, int slot);
size_t ssh_refusal(const char *why, const uint8_t **p);		/* what to send instead of a session, for all to see */
size_t ssh_input(struct ssh *s, const uint8_t *d, size_t n);	/* returns bytes consumed */
void ssh_poll(struct ssh *s);					/* timers, shell output, exit */

void ssh_bye(struct ssh *s, const char *why);			/* tells the client, then ends */

/* provided by the environment */
extern uint8_t ssh_host_key[64], ssh_host_pub[32];
size_t ssh_room(struct ssh *s);			/* free space towards the network */
void ssh_out(struct ssh *s, const void *d, size_t n);
bool ch_runs(struct ssh *s);			/* the command has been copied: the end of rx is free */
size_t ch_room(struct ssh *s);			/* free space towards the shell */
void ch_put(struct ssh *s, const uint8_t *d, size_t n);
size_t ch_get(struct ssh *s, uint8_t *d, size_t max);
void ch_start(struct ssh *s, const char *cmd, size_t n);
void ch_size(struct ssh *s, uint32_t cols, uint32_t rows);
int ch_exit(struct ssh *s);			/* exit status, or -1 while running */
bool ssh_check_pw(const uint8_t *pw, size_t n);
int ssh_check_key(const uint8_t key[32]);	/* 0, or the number of an ed25519 key that may log in */
int ssh_only(const uint8_t key[32]);		/* 0, or the number of a key that is tied to a command */
void ssh_login(struct ssh *s, int how);		/* somebody has tried: 0 wrong, 'p' with the password, '1' to '4' with a key */
bool ssh_wait(struct ssh *s);			/* too many wrong ones from there */
const char *ssh_methods(void);			/* ways to log in, for the client */
void ssh_rand(void *d, size_t n);
uint32_t ssh_ms(void);
#endif
