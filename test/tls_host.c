/* The board's TLS client on a PC, under user-mode QEMU: tls_host PORT NAME [nocheck]. Asks 127.0.0.1 for / and prints the answer. */
#include "../user/tls.c"
const struct applet applets[1]; char scratch[1920];
long pico(const char *q, char *r, u32 max) { u8 b[32]; int fd = sys(NR_open, "/dev/urandom", 0, 0), i; sys(NR_read, fd, b, 32); sys(NR_close, fd); for (i = 0; i < 32; i++) r[2 * i] = "0123456789abcdef"[b[i] >> 4], r[2 * i + 1] = "0123456789abcdef"[b[i] & 15]; r[64] = 0; return 64; }
long hear(int fd, char *b, u32 n, const char *line) { long k = sys(NR_read, fd, b, n); return k > 0 ? k : -1; }
int say(int fd, const char *b, u32 n) { return sys(NR_write, fd, b, n) == (long)n ? 0 : -1; }
int dial(const char *host, const char *port, char *line) { return -111; }
int init_main(int, char **);
int run_main(int c, char **v)
{
	struct { u16 f; u8 p[2]; u8 ip[4]; u8 z[8]; } a = { 2, { 0 }, { 127, 0, 0, 1 } }; int fd = sys(281, 2, 1, 0), port = num(v[1], NULL); long r, tot = 0; char b[1000];
	if (!strcmp(v[1], "self")) {	/* self FILE: certificates, each with a 2-byte length in front, that signed themselves */
		static struct tls t; static u8 d[8192]; u8 l[2]; struct cert ct; int good = 0, odd = 0, wrong = 0; const char *w; T = &t; fd = sys(NR_open, v[2], 0, 0);
		while (sys(NR_read, fd, l, 2) == 2) { u32 n = l[0] << 8 | l[1]; sys(NR_read, fd, d, n); if ((w = parse(&ct, d, n)) || !ct.sigtype || !ct.key.type) { odd++; continue; } if (signed_by(&ct.key, &ct)) good++; else wrong++; d[n - 5] ^= 4; if (parse(&ct, d, n) || !signed_by(&ct.key, &ct)) continue; wrong++; }
		pf("%d good, %d of other kinds, %d wrong\n", good, odd, wrong); return wrong;
	}
	a.p[0] = port >> 8; a.p[1] = port; if (sys(283, fd, &a, 16) < 0) return 9;
	if (tls_open(fd, "", v[2], c < 4)) { pf("refused: %s\n", tls_why()); return 1; }
	tls_say("GET / HTTP/1.0\r\n\r\n", 18); while ((r = tls_hear(b, sizeof b)) > 0) { if (tot < 300) sys(NR_write, 1, b, r < 300 ? r : 300); tot += r; }
	pf("\n[%u bytes]\n", (u32)tot); tls_close(); return 0;
}
int cmain2(int c, char **v, char **e) { int r; environ = e; r = run_main(c, v); flush(); return r; }
