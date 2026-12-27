/* Runs boot/ssh.c on a PC behind a TCP port, with /bin/sh on a pty. For testing with real clients. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <time.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/random.h>
#include <arpa/inet.h>
#include "../boot/ssh.h"
#include "../boot/crypto/monocypher-ed25519.h"
uint8_t ssh_host_key[64], ssh_host_pub[32];
static uint8_t salt[16], hash[32]; static int fd, pt = -1, pid, st = -1; static uint8_t ob[8192]; static size_t on;
size_t ssh_room(struct ssh *s) { return sizeof ob - on; }
void ssh_out(struct ssh *s, const void *d, size_t n) { memcpy(ob + on, d, n); on += n; }
size_t ch_room(struct ssh *s) { return 512; }
void ch_put(struct ssh *s, const uint8_t *d, size_t n) { while (n) { ssize_t r = write(pt, d, n); if (r > 0) d += r, n -= r; } }
size_t ch_get(struct ssh *s, uint8_t *d, size_t m) { ssize_t r = pt < 0 ? 0 : read(pt, d, m); return r > 0 ? r : 0; }
void ch_start(struct ssh *s, const char *c, size_t n) { char *cmd = c ? strndup(c, n) : NULL; st = -1; pid = forkpty(&pt, 0, 0, 0); if (!pid) { if (cmd) execl("/bin/sh", "sh", "-c", cmd, NULL); execl("/bin/sh", "sh", NULL); } fcntl(pt, F_SETFL, O_NONBLOCK); }
void ch_size(struct ssh *s, uint32_t c, uint32_t r) { }
int ch_exit(struct ssh *s) { int w; struct pollfd p = { pt, POLLIN }; if (st < 0 && waitpid(pid, &w, WNOHANG) == pid) st = WIFEXITED(w) ? WEXITSTATUS(w) : 128 + WTERMSIG(w); if (st >= 0 && poll(&p, 1, 0) > 0 && p.revents & POLLIN) return -1; return st; }
static uint8_t good[32]; /* the key in KEY=hex may log in */
int ssh_only(const uint8_t *k) { return 0; }
bool ssh_check_key(const uint8_t *k) { return !memcmp(k, good, 32); } const char *ssh_methods(void) { return "publickey,password"; }
bool ssh_check_pw(const uint8_t *p, size_t n) { uint8_t h[32]; pw_hash(h, (const char *)p, n, salt); return !memcmp(h, hash, 32); }
void ssh_login(struct ssh *s, bool good) { } bool ssh_wait(struct ssh *s) { return false; }
void ssh_rand(void *d, size_t n) { if (getrandom(d, n, 0)) {} }
uint32_t ssh_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }
int main(int c, char **v)
{
	uint8_t seed[32] = { 7 }; int l = socket(AF_INET, SOCK_STREAM, 0), o = 1; struct sockaddr_in a = { AF_INET, htons(atoi(v[1])), { htonl(INADDR_LOOPBACK) } };
	static struct ssh s; uint8_t b[700]; size_t bn;
	crypto_ed25519_key_pair(ssh_host_key, ssh_host_pub, seed); ssh_rand(salt, 16); pw_hash(hash, "luna123", 7, salt);
	if (getenv("KEY")) for (int i = 0; i < 32; i++) sscanf(getenv("KEY") + 2 * i, "%2hhx", good + i);
	signal(SIGPIPE, SIG_IGN); setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &o, 4); if (bind(l, (void *)&a, sizeof a)) return 1; listen(l, 5);
	while ((fd = accept(l, 0, 0)) >= 0) {
		on = bn = 0; pt = -1; fcntl(fd, F_SETFL, O_NONBLOCK); ssh_open(&s, 0);
		for (;;) {
			ssize_t r; size_t u;
			if (bn < sizeof b) { r = read(fd, b + bn, 1 + rand() % (sizeof b - bn)); if (r == 0) break; if (r > 0) bn += r; }
			u = ssh_input(&s, b, bn); memmove(b, b + u, bn - u); bn -= u;
			ssh_poll(&s);
			if (on && (r = write(fd, ob, on)) > 0) memmove(ob, ob + r, on - r), on -= r;
			if (s.dead && !on) break;
			usleep(100);
		}
		close(fd); if (pt >= 0) { close(pt); if (st < 0) kill(pid, SIGHUP), waitpid(pid, 0, 0); }
	}
}
