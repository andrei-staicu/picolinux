/* What the packages with a page of their own have in common: a program that the board's web server runs for every
 * request, with the folder /root/www/NAME and its data in /data/NAME, which belongs to the user www.
 * A page sends everything with POST: the first line of the body is the password, the next ones what is asked. */
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
static unsigned long_ror(unsigned x, int n) { return x >> n | x << (32 - n); }
static void sha256(const void *data, unsigned len, unsigned char *out)	/* up to 180 bytes */
{
	static const unsigned k[64] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
		0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
	unsigned h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 }, w[64], v[8], i, j, n = (len + 72) / 64 * 64; unsigned char b[256] = { 0 };
	memcpy(b, data, len); b[len] = 0x80; b[n - 1] = len * 8; b[n - 2] = len >> 5;
	for (j = 0; j < n; j += 64) {
		for (i = 0; i < 16; i++) w[i] = b[j + 4 * i] << 24 | b[j + 4 * i + 1] << 16 | b[j + 4 * i + 2] << 8 | b[j + 4 * i + 3];
		for (; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (long_ror(w[i - 15], 7) ^ long_ror(w[i - 15], 18) ^ w[i - 15] >> 3) + (long_ror(w[i - 2], 17) ^ long_ror(w[i - 2], 19) ^ w[i - 2] >> 10);
		memcpy(v, h, 32);
		for (i = 0; i < 64; i++) { unsigned a = v[7] + (long_ror(v[4], 6) ^ long_ror(v[4], 11) ^ long_ror(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i], c = (long_ror(v[0], 2) ^ long_ror(v[0], 13) ^ long_ror(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2])); v[7] = v[6]; v[6] = v[5]; v[5] = v[4]; v[4] = v[3] + a; v[3] = v[2]; v[2] = v[1]; v[1] = v[0]; v[0] = a + c; }
		for (i = 0; i < 8; i++) h[i] += v[i];
	}
	for (i = 0; i < 32; i++) out[i] = h[i / 4] >> (24 - i % 4 * 8);
}
/* ---- the request ---- */
static unsigned char in_[1024]; static int in_n, in_at, in_left = -1;
static int more(void)			/* bytes of the body that wait in in_ + in_at; 0 at its end */
{
	const char *l; if (in_at < in_n) return in_n - in_at; if (in_left < 0) in_left = (l = getenv("CONTENT_LENGTH")) ? atoi(l) : 0; in_at = in_n = 0; if (in_left <= 0) return 0;
	in_n = read(0, in_, in_left < (int)sizeof in_ ? in_left : (int)sizeof in_); if (in_n <= 0) { in_n = 0; return 0; } in_left -= in_n; return in_n;
}
static int line(char *b, int max) { int n = 0, any = 0; while (more()) { int c = in_[in_at++]; any = 1; if (c == '\n') break; if (n < max - 1) b[n++] = c; } b[n] = 0; return any; }	/* the next line; 0 when there is none */
static char *rest(int max, int *n) { char *b = malloc(max + 1); int k; *n = 0; if (!b) return NULL; while ((k = more())) { if (*n + k > max) { free(b); return NULL; } memcpy(b + *n, in_ + in_at, k); *n += k; in_at = in_n; } b[*n] = 0; return b; }	/* what is left of it; NULL when it is longer than max */
static void head(const char *type) { printf("Content-Type: %s\nX-Content-Type-Options: nosniff\n\n", type); }
static int no(const char *status, const char *why) { int k, n = 0; while ((k = more()) && (n += k) < 65536) in_at = in_n; printf("Status: %s\nContent-Type: text/plain; charset=utf-8\n\n%s\n", status, why); return 0; }	/* a short body is read to its end, or the browser does not see the answer */
static void quoted(const char *s, int n)	/* as JSON wants it */
{ putchar('"'); for (; n-- && *s; s++) if (*s == '"' || *s == '\\') putchar('\\'), putchar(*s); else if (*s == '\n') putchar('\\'), putchar('n'); else if ((unsigned char)*s < 32) printf("\\u%04x", *s); else putchar(*s); putchar('"'); }
static int good_name(const char *s) { int n = strlen(s), i; if (!n || n > 60 || *s == '.' || s[n - 1] == '~') return 0; for (i = 0; i < n; i++) if ((unsigned char)s[i] < 32 || s[i] == 127 || strchr("/\\\"<>|?*", s[i])) return 0; return 1; }
static int room(void) { unsigned f[24]; if (syscall(266, (long)"/data", 88, (long)f, 0, 0, 0) < 0) return 0; return f[6] * (f[1] / 512) / 2; }	/* KB that are free in /data */
/* ---- the password: a salt of 16 letters and a hash, both in hexadecimal, in /data/NAME/.password ---- */
static void digest(const char *salt, const char *pw, char *out) { unsigned char h[32], b[180]; int i, n = strlen(pw) > 100 ? 100 : strlen(pw); memcpy(b, salt, 16); memcpy(b + 16, pw, n); sha256(b, 16 + n, h); memcpy(b + 32, salt, 16); for (i = 0; i < 100; i++) memcpy(b, h, 32), sha256(b, 48, h);	/* it runs for every request: no more than a few milliseconds */ for (i = 0; i < 16; i++) sprintf(out + 2 * i, "%02x", h[i]); }
static int stored(char *b) { FILE *f = fopen(".password", "r"); int n; if (!f) return 0; n = fread(b, 1, 48, f); b[48] = 0; fclose(f); return n == 48; }
static int allowed(void)		/* the first line of the body; 1 when it is right, or none is wanted. The answer to a wrong one takes its time */
{
	char pw[104], have[52], is[36]; line(pw, sizeof pw); if (!stored(have)) return 1; digest(have, pw, is); if (!memcmp(is, have + 16, 32)) return 1;
	usleep(1500000); no("403 Forbidden", *pw ? "wrong password" : "password"); return 0;
}
/* ---- NAME on [PASSWORD], NAME off ---- */
static int page_on(const char *name, const char *pw, int must)
{
	char b[400], h[36]; unsigned char r[8]; int fd, i; FILE *f;
	if (syscall(201, 0, 0, 0, 0, 0, 0)) { fprintf(stderr, "%s: only root can do this\n", name); return 1; }
	snprintf(b, sizeof b, "mkdir -p /root/www/%s /data/%s; ln -sf /usr/local/share/%s/index.html /root/www/%s/index.html; ln -sf /usr/local/bin/%s /root/www/%s/api; chown www:www /data/%s; chmod 700 /data/%s", name, name, name, name, name, name, name, name); if (system(b)) return 1;
	snprintf(b, sizeof b, "/data/%s", name); chdir(b);
	if (!pw && must && !stored(b)) { printf("Password for this page (6 or more characters, not the one for SSH): "); fflush(stdout); system("stty -echo 2> /dev/null"); if (!fgets(b, 100, stdin)) b[0] = 0; system("stty echo 2> /dev/null; echo"); b[strcspn(b, "\r\n")] = 0; pw = b; }
	if (pw && *pw) {
		if (strlen(pw) < 6) { fprintf(stderr, "%s: a password has 6 or more characters\n", name); return 1; } fd = open("/dev/urandom", O_RDONLY); if (fd < 0 || read(fd, r, 8) != 8) return 1; close(fd);
		{ char salt[20], p2[104]; strncpy(p2, pw, 103); p2[103] = 0; for (i = 0; i < 8; i++) sprintf(salt + 2 * i, "%02x", r[i]); digest(salt, p2, h); if (!(f = fopen(".password", "w"))) { perror(".password"); return 1; } fprintf(f, "%s%s", salt, h); fclose(f); system("chown www:www .password; chmod 600 .password"); }
	} else if (must && !stored(b)) { fprintf(stderr, "%s: it needs a password\n", name); return 1; }
	snprintf(b, sizeof b, "[ -s /etc/web ] || web on > /dev/null; echo http://$(hostname).local/%s/", name); return system(b);
}
static int page_off(const char *name) { char b[80]; snprintf(b, sizeof b, "rm -rf /root/www/%s", name); system(b); printf("the page is gone; what it had stays in /data/%s\n", name); return 0; }
