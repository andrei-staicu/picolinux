/* network commands: wifi, ip, ping, wget, curl, nc, passwd, sshkey */
#include "pico.h"
#include "tls.h"
int ask(const char *q, char *b, u32 max, int hide)
{
	struct termios t; int tty = term(0, &t); long r;
	ps(q); flush();
	if (tty && hide) { t.l &= ~8; sys(NR_ioctl, 0, 0x5402, &t); }
	for (r = 0; r < (long)max - 1 && sys(NR_read, 0, b + r, 1) == 1 && b[r++] != '\n'; ) ;	/* one line, so that a script can answer several questions */
	if (tty && hide) { t.l |= 8; sys(NR_ioctl, 0, 0x5402, &t); ps("\n"); }
	while (r && (b[r - 1] == '\n' || b[r - 1] == '\r')) r--;
	b[r] = 0; return r;
}
int wifi_main(int c, char **v)
{
	char *const b = scratch, *const q = scratch + 800; long r; int i; char *p;
	if (c < 2 || !strcmp(v[1], "status")) { if ((r = pico("net", b, 768)) < 0) return fail("wifi", r); ps(b); return 0; }
	if (!strcmp(v[1], "scan")) {
		if ((r = pico("scan", NULL, 0)) < 0) return fail("wifi", r);
		for (i = 0; i < 40; i++) { nap(250); if ((r = pico("scanned", b, 768)) < 0) return fail("wifi", r); if (b[0] == 'd') break; }
		ps("  dBm  lock  name\n");
		for (p = strchr(b, '\n'); p && p[1]; ) {
			char *a = p + 1, *l = strchr(a, ' '), *n = l ? strchr(l + 1, ' ') : NULL;
			p = strchr(a, '\n'); if (p) *p = 0;
			if (!n) break;
			*l = 0; pf("%5s  %s   %s\n", a, l[1] == '1' ? "yes" : "no ", n + 1);
		}
		return 0;
	}
	if ((!strcmp(v[1], "join") || !strcmp(v[1], "own")) && c > 2) {	/* own: a network that the board makes itself; its name is marked with a 1 in front */
		u32 n = strlen(v[2]); int own = v[1][0] == 'o';
		if (n > 32) return fail(v[2], 22);
		memcpy(q, "join\n\1", 6); memcpy(q + 5 + own, v[2], n); n += own; q[5 + n] = '\n'; p = q + 6 + n; *p = 0;
		if (c > 3) { if (strlen(v[3]) > 63) return fail("password", 22); memcpy(p, v[3], strlen(v[3]) + 1); }
		else ask(own ? "Password for the guests (8 or more characters, empty: open to everybody): " : "Wi-Fi password (empty if none): ", p, 64, 1);
		if (*p && strlen(p) < 8) { ps("Wi-Fi passwords have at least 8 characters\n"); return 1; }
		if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r);
		if (store("/etc/wifi", q + 5, strlen(q + 5))) return 1;
	}
	else if (!strcmp(v[1], "country") && c == 3 && strlen(v[2]) == 2) {	/* which channels are allowed */
		memcpy(q, "country ", 8); memcpy(q + 8, v[2], 3); if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r);
		if (store("/etc/country", v[2], 2)) return 1;
		ps("saved; it counts from the next start of the radio (reboot if it is on)\n"); return 0;
	}
	else if (!strcmp(v[1], "on")) { memcpy(q, "join\n", 6); if ((r = load("/etc/wifi", q + 5, 100)) <= 0) return fail("no saved network, use wifi join NAME", 2); if ((r = pico(q, NULL, 0)) < 0) return fail("wifi", r); }
	else if (!strcmp(v[1], "off")) return (r = pico("leave", NULL, 0)) < 0 ? fail("wifi", r) : 0;
	else if (!strcmp(v[1], "forget")) { sys(NR_unlink, "/etc/wifi"); return (r = pico("leave", NULL, 0)) < 0 ? fail("wifi", r) : 0; }
	else return usage();
	for (i = 0; i < 100; i++) { nap(250); if (pico("net", b, 768) < 0 || strstr(b, ", connected") || strstr(b, ", wrong") || (i > 60 && strstr(b, "not found"))) break; }
	ps(b); if (strstr(b, "own network")) ps("Whoever joins it finds the page at http://192.168.4.1; there is no internet behind it.\n"); return strstr(b, ", connected") ? 0 : 1;
}
int passwd_main(int c, char **v)
{
	char *const q = scratch, *const a = scratch + 200, *const r = scratch + 400; long e;
	if (c > 1 && strcmp(v[1], "root")) {
		if (strcmp(v[1], "off")) return usage();
		if (pico("nopw", NULL, 0) < 0) { ps("add a key first, with sshkey\n"); return 1; }
		sys(NR_unlink, "/etc/ssh_password"); ps("Only keys can log in now.\n"); return 0;
	}
	memcpy(q, "passwd ", 8);
	if (ask("New password for root over SSH (6 or more characters): ", q + 7, 100, 1) < 6) { ps("too short, nothing changed\n"); return 1; }
	ask("Retype new password: ", a, 100, 1);
	if (strcmp(q + 7, a)) { ps("they differ, nothing changed\n"); return 1; }
	e = pico(q, r, 97); memset(q, 0, 400);
	if (e < 0) return fail("passwd", e);
	if (strlen(r) != 96 || store("/etc/ssh_password", r, 96)) return 1;
	{ char (*u)[65] = (void *)scratch; sys(NR_uname, u); pf("passwd: password updated successfully\nFrom the other computer: ssh root@%s.local\n", u[1]); } return 0;
}
/* Keys that may log in: up to four, one line of KEYREC characters each. */
static int b64(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; }
int sshkey_main(int c, char **v)
{
	char *const f = scratch, *const in = scratch + 400, *p, *e, q[80]; long n = load("/etc/ssh_keys", f, 4 * KEYREC + 1), r, i, k = 0, bits = 0; u32 a = 0; u8 *const o = (u8 *)scratch + 1000; const char *only = NULL;
	if (n < 0) n = 0;
	n /= KEYREC;
	if (c == 3 && !strcmp(v[1], "run")) {	/* core 1 starts this for a key that is tied to a command */
		char *w[] = { "sh", "-c", NULL, NULL }; i = num(v[2], NULL); if (i < 1 || i > n || (e = f + (i - 1) * KEYREC + 65)[0] != '!') return bad("no command for this key");
		e[30] = 0; w[2] = e + 1; return run(w);
	}
	if (c == 1) { for (i = 0; i < n; i++) { f[(i + 1) * KEYREC - 1] = 0; e = f + i * KEYREC + 65; if (*e == '!') pf("%d  only: %s\n", (int)i + 1, e + 1); else pf("%d  %s\n", (int)i + 1, e); } if (!n) ps("no keys; from the other computer: ssh root@pico.local sshkey add < ~/.ssh/id_ed25519.pub\n"); return 0; }
	if (!strcmp(v[1], "del") && c == 3 && (i = num(v[2], NULL)) > 0 && i <= n) memmove(f + (i - 1) * KEYREC, f + i * KEYREC, (n - i) * KEYREC), n--;
	else if (!strcmp(v[1], "add")) {
		if (c > 3 && !strcmp(v[2], "--only")) { only = v[3]; if (!*only || strlen(only) > 28) return bad("the command for --only has 1 to 28 characters"); v += 2; c -= 2; }
		if (n == 4) { ps("four keys already; sshkey del 1 makes room\n"); return 1; }
		for (i = 2; i < c && k + strlen(v[i]) < 500; i++) { memcpy(in + k, v[i], strlen(v[i])); k += strlen(v[i]); in[k++] = ' '; }
		if (c == 2) while (k < 500 && (r = sys(NR_read, 0, in + k, 500 - k)) > 0) { k += r; if (in[k - 1] == '\n') break; }
		in[k] = 0; for (e = in; (u8)*e >= 32; e++) ; *e = 0;
		for (p = strstr(in, "ssh-ed25519 "), i = 0, p = p ? p + 12 : e; i < 51 && (r = b64(*p)) >= 0; p++) { a = a << 6 | r; if ((bits += 6) >= 8) bits -= 8, o[i++] = a >> bits; }
		if (i < 51 || memcmp(o, "\0\0\0\x0bssh-ed25519\0\0\0\x20", 19)) { ps("this is not an ssh-ed25519 public key; ssh-keygen -t ed25519 makes one\n"); return 1; }
		while (*p && *p != ' ') p++;
		while (*p == ' ') p++;
		p[30] = 0; e = f + n++ * KEYREC; memset(e, ' ', KEYREC);
		for (i = 0; i < 32; i++) e[2 * i] = "0123456789abcdef"[o[19 + i] >> 4], e[2 * i + 1] = "0123456789abcdef"[o[19 + i] & 15];
		while (*p == '!') p++;
		if (only) e[65] = '!', memcpy(e + 66, only, strlen(only)); else memcpy(e + 65, *p ? p : "key", *p ? strlen(p) : 3); e[KEYREC - 1] = '\n';
	}
	else return usage();
	if (store("/etc/ssh_keys", f, n * KEYREC)) return 1;
	for (i = 0; i < 4; i++) { memcpy(q, "sshkey 0", 9); q[7] += i; if (i < n) q[8] = ' ', memcpy(q + 9, f + i * KEYREC, 64), q[73] = f[i * KEYREC + 65] == '!' ? '!' : 0, q[74] = 0; if ((r = pico(q, NULL, 0)) < 0) return fail("sshkey", r); }
	pf("%d of 4 keys may log in\n", (int)n);
	if (!n && load("/etc/ssh_password", in, 2) < 0) ps("There is no password either: set one now with passwd, or only USB will work.\n");
	return 0;
}
/* The address that /etc/hosts has for a name, or the name itself */
static const char *hosts(const char *name, char *ip)
{
	char l[128]; int fd = sys(NR_open, "/etc/hosts", 0, 0), n = 0, k; char ch; long r; u32 m = strlen(name); if (fd < 0) return name;
	do {
		r = sys(NR_read, fd, &ch, 1); if (r == 1 && ch != '\n') { if (n < 127) l[n++] = ch <= ' ' ? ' ' : ch; continue; }
		for (l[n] = 0, k = 0; l[k] && l[k] != ' ' && l[k] != '#'; k++) ;
		if (k && k < 16 && l[k] == ' ' && !strchr(l, ':')) { const char *q = l + k; while ((q = strstr(q + 1, name))) if (q[-1] == ' ' && (!q[m] || q[m] == ' ' || q[m] == '#')) { memcpy(ip, l, k); ip[k] = 0; sys(NR_close, fd); return ip; } }
		n = 0;
	} while (r == 1);
	sys(NR_close, fd); return name;
}
/* A TCP connection as a file descriptor, or a negative error. */
static int attach(char slot, char *line)	/* the terminal of a call, without anything a terminal does */
{
	char tty[] = "/dev/hvc0"; struct termios t; int fd;
	memcpy(line, "line ", 5); line[5] = slot; line[6] = 0; tty[8] = slot;
	if ((fd = sys(NR_open, tty, 2 | 0400, 0)) < 0) return fd;
	sys(NR_ioctl, fd, 0x5401, &t); t.i = t.o = t.l = 0; t.cc[6] = 0; t.cc[5] = 2; sys(NR_ioctl, fd, 0x5402, &t); return fd;
}
/* Sleeps until somebody calls this port; who: his address and port, 24 bytes. The port stays open for 5 s after the last call of this. */
int welcome(const char *port, char *who)
{
	char q[24] = "accept ", r[40], line[8]; struct termios t; int fd; long e; u32 l = strlen(port); if (l > 5) return -22; memcpy(q + 7, port, l + 1);
	do { if ((e = pico(q, r, sizeof r)) < 0) return e; } while (!r[0]);
	for (l = 0; r[2 + l] && l < 23; l++) who[l] = r[2 + l]; who[l] = 0;
	if ((fd = attach(r[0], line)) < 0) return fd;
	sys(NR_ioctl, fd, 0x5401, &t); t.cc[6] = 1; t.cc[5] = 0; sys(NR_ioctl, fd, 0x5402, &t);	/* a read waits for something, or for the end */
	pico(line, r, sizeof r); return fd;
}
/* serve [-v] PORT COMMAND..: a server out of any program: it runs once for each caller, who is its input and output */
int serve_main(int c, char **v)
{
	char who[24], peer[48], *e[24], *a[1]; int fd, pid, n, loud; u32 sa[5] = { 1 }, i; char path[120]; const char *w; volatile long err = 0; (void)a;
	loud = opts(&c, &v, "v", NULL) & 1; if (c < 2) return usage(); w = whereis(v[1], path);
	sys(NR_sigaction, 17, sa, 0, 8);	/* who has ended is forgotten at once */
	for (n = 0; environ[n] && n < 21; n++) e[n] = environ[n]; e[n++] = peer; e[n] = NULL;
	for (;;) {
		if ((fd = welcome(v[0], who)) < 0) { if (fd == -4) continue; return fail(v[0], fd); }
		memcpy(peer, "REMOTE_ADDR=", 12); for (i = 0; who[i] && who[i] != ' '; i++) peer[12 + i] = who[i]; peer[12 + i] = 0;
		if (loud) pf("%s\n", who), flush();
		if (!(pid = vfork())) { sa[0] = 0; sys(NR_sigaction, 17, sa, 0, 8); sys(NR_sigaction, 1, sa, 0, 8); sys(NR_setsid); sys(NR_dup2, fd, 0); sys(NR_dup2, fd, 1); sys(NR_close, fd); sys(NR_ioctl, 0, 0x540e, 0);	/* its terminal: when the caller vanishes, the program ends, too */
			 err = sys(NR_execve, w, v + 1, e); sys(NR_exit, 127); }
		sys(NR_close, fd); if (err) return fail(v[1], err); if (pid < 0) nap(500);
	}
}
int dial(const char *host, const char *port, char *line)
{
	char q[96], r[16], ip[16]; int i, fd; long e; u32 n, m = strlen(port); host = hosts(host, ip); n = strlen(host);
	if (n + m > 70) return -36;
	memcpy(q, "dial ", 5); memcpy(q + 5, host, n); q[5 + n] = ' '; memcpy(q + 6 + n, port, m + 1);
	if ((e = pico(q, r, sizeof r)) < 0) return e;
	if ((fd = attach(r[0], line)) < 0) return fd;
	for (i = 0; i < 100; i++) {
		if ((e = pico(line, r, sizeof r)) < 0) break;
		if (r[0] == 'o' || !strcmp(r, "closed")) return fd;
		if (r[0] == 'f') { e = -111; break; }
		nap(100); e = -110;
	}
	sys(NR_close, fd); return e;
}
/* Waits up to 0.2 s: bytes read, 0 for nothing yet, -1 when the other side has finished. */
long hear(int fd, char *b, u32 n, const char *line)
{
	char r[16]; long k = sys(NR_read, fd, b, n);
	if (k > 0) return k;
	if (pico(line, r, sizeof r) >= 0 && r[0] == 'o') return 0;
	k = sys(NR_read, fd, b, n); return k > 0 ? k : -1;
}
int say(int fd, const char *b, u32 n)
{ long r; while (n) { if ((r = sys(NR_write, fd, b, n)) <= 0) return -1; b += r; n -= r; } return 0; }
static void hang(int fd);
int nc_main(int c, char **v)
{
	char line[8]; struct { int fd; short ev, re; } p[2] = { { 0, 1, 0 }, { 0, 1, 0 } }; long r; int fd, n = 2, quiet = 0, i, tls;
	if (c == 3 && !strcmp(v[1], "-l")) {	/* one caller */
		char who[24]; if ((fd = welcome(v[2], who)) < 0) return fail(v[2], fd); n = 2; p[0].fd = fd;
		while (sys(NR_poll, p, n, -1) > 0) { if (n > 1 && p[1].re) { if ((r = sys(NR_read, 0, scratch, 1024)) <= 0) n = 1; else if (say(fd, scratch, r)) break; } if (p[0].re) { if ((r = sys(NR_read, fd, scratch, 1024)) <= 0) break; sys(NR_write, 1, scratch, r); } }
		sys(NR_close, fd); return 0;
	}
	if (c == 4 && !strcmp(v[1], "-u")) {	/* every piece of the input is a datagram */
		u32 port = num(v[3], NULL); char *h = scratch + 1200; const char *e = h; if (!port || port > 65535) return usage();
		while (quiet < 60) {
			if (sys(NR_poll, p + 1, n - 1, 50) > 0 && n > 1) { if ((r = sys(NR_read, 0, scratch, MAXUDP)) <= 0) n = 1; else if ((r = datagram(v[2], port, scratch, r)) < 0) return fail(v[2], r); quiet = 0; }
			if (pico("udpgot", h, 600) > 0) { for (e = h, r = 0; *e; r++) { u32 x = 0; for (i = 0; i < 2; i++, e++) x = x * 16 + (*e > '9' ? *e - 'a' + 10 : *e - '0'); scratch[r] = x; } sys(NR_write, 1, scratch, r); quiet = 0; } else if (n == 1) quiet++;
		}
		return 0;
	}
	if (me[0] == 'n' && c > 3 && v[1][0] == '-' && strchr(v[1], 'z')) {	/* nc -z HOST PORT[-PORT]: who answers there? */
		int i, a, b, any = 1; const char *q; char no[8]; for (i = 2; i < c && v[i][0] == '-'; i++) if (v[i][1] == 'w') i++; if (c - i != 2) return usage();
		for (a = num(v[i + 1], &q), b = *q == '-' ? (int)num(q + 1, NULL) : a; a <= b; a++) { char *o = no + 7; int x = a; *o = 0; do *--o = '0' + x % 10; while (x /= 10); fd = dial(v[i], o, line); if (fd >= 0) sys(NR_close, fd), any = 0; if (fd >= 0 || b == a) pf("%s port %d %s\n", v[i], a, fd >= 0 ? "is open" : fd == -111 ? "is closed" : "does not answer"); flush(); }
		return any;
	}
	if ((tls = me[0] == 'n' && c == 4 && !strcmp(v[1], "-c"))) v++, c--;
	if (c != 3 && !(c == 2 && me[0] == 't')) return usage();
	if ((fd = dial(v[1], c == 3 ? v[2] : "23", line)) < 0) return fail(v[1], fd);
	if (tls) {	/* encrypted: until the other side ends it, or the input does */
		if (tls_open(fd, line, v[1], 1)) { sys(NR_close, fd); return bad(tls_why()); } p[0].fd = fd;
		while (sys(NR_poll, p, 2, -1) > 0) {
			if (p[1].re) { if ((r = sys(NR_read, 0, scratch, 1000)) <= 0 || tls_say(scratch, r)) break; }
			if (p[0].re) { do { if ((r = tls_hear(scratch, 1000)) < 0) goto end; if (r) sys(NR_write, 1, scratch, r); } while (r == 1000); if (!r && pico(line, scratch, 16) >= 0 && scratch[0] != 'o') break; }
		}
end:		hang(fd); return 0;
	}
	for (p[0].fd = fd; quiet < 15; ) {	/* after the input ends, stay until it is silent for 3 s */
		if (sys(NR_poll, p, n, 200) < 0) break;
		if (n > 1 && p[1].re) { if ((r = sys(NR_read, 0, scratch, 1024)) <= 0) n = 1; else if (say(fd, scratch, r)) break; }
		if (p[0].re || !(n > 1 && p[1].re)) { if ((r = hear(fd, scratch, 1024, line)) < 0) break; if (r > 0) { quiet = 0; sys(NR_write, 1, scratch, r); } else if (n == 1) quiet++; }
	}
	sys(NR_close, fd); return 0;
}
/* wget and curl: HTTP/1.0, also over TLS */
static long hear1(int fd, char *b, u32 n, const char *line) { return tls_on() ? tls_hear(b, n) : hear(fd, b, n, line); }
static int say1(int fd, const char *b, u32 n) { return tls_on() ? tls_say(b, n) : say(fd, b, n); }
static void hang(int fd) { tls_close(); sys(NR_close, fd); }
enum { W_q = 1, W_O = 2 };				/* wget -q -O FILE */
enum { K_s = 1, K_S = 2, K_f = 4, K_L = 8, K_i = 16, K_I = 32, K_O = 64, K_o = 128, K_X = 256, K_d = 512, K_H = 1024, K_k = 2048, K_v = 4096 };
/* curl -K FILE: lines  url = ".."  and  header = ".."  as in the real one. What is secret stands there and not in the command, which everybody can see in ps. */
static char *setting_(char *p, const char *what, char **rest)	/* the next one of them, without its quotes; *rest: where to go on, with the line put together again by then */
{
	u32 n = strlen(what); char *e, *q; for (; p && *p; p = *e ? e + 1 : e) { while (*p == ' ' || *p == '\t') p++; for (e = p; *e && *e != '\n'; e++) ; if (strncmp(p, what, n)) continue; q = p + n; while (*q == ' ' || *q == '=') q++; if (*q != '"') continue; p = ++q; while (q < e && *q != '"') q++; *rest = q; return p; } return NULL;
}
static u32 quoted_(const char *s) { u32 n = 0; while (s[n] && s[n] != '"' && s[n] != '\n') n++; return n; }
static char *add(char *p, const char *s) { u32 n = strlen(s); if (p && p + n < scratch + 1000) { memcpy(p, s, n); return p + n; } return NULL; }
static u32 seconds10(void) { struct ts t; sys(NR_clock_gettime, 1, &t); return (u32)t.s * 10 + (u32)t.ns / 100000000; }
static void progress(const char *name, u32 got, u32 want, u32 t0)
{
	u32 t = seconds10() - t0; flush(); ofd = 2; pf("\r%-24s ", name);
	if (want) pf("%3u%%  ", want > 100000 ? got / (want / 100) : got * 100 / want);
	pf("%u KB  %u KB/s\033[K", (got + 1023) / 1024, t ? got / t * 10 / 1024 : 0); flush(); ofd = 1;
}
static long body(int fd, const char *p, long n) { static signed char f = -1; long r; if (f < 0) f = isfile(fd); if (f) return tofile(fd, p, n); return !p || (r = sys(NR_write, fd, p, n)) == n ? 0 : r < 0 ? r : -28; }
int wget_main(int c, char **v)
{
	char *const url = scratch + 1024, *b = scratch, *big = NULL, line[8], *h, *p, *q, *path, **args = v + 1; char *conf = NULL, *c1; const char *port, *a[7] = { NULL }, *file = NULL, *name, *method, *data = NULL;
	int tls, fd, out = 1, hops = 0, code, idle, curl = me[0] == 'c', bar, quiet, typed = 0, patient; long r, n; u32 got, want, t0, last, f;
	if (c > 2 && v[1][0] != '-') { char *u = v[1]; memmove(v + 1, v + 2, (c - 2) * sizeof *v); v[c - 1] = u; }	/* the address may come first */
	f = curl ? opts(&c, &v, "sSfLiIOo:X:d:H:kvu:K:y:", a) : opts(&c, &v, "qO:k", a);
	if (curl && a[5]) { u32 k; if ((fd = sys(NR_open, a[5], 0, 0)) < 0) return fail(a[5], fd); conf = readall(fd, &k, NULL); sys(NR_close, fd); if (!conf) return fail(a[5], 12); }
	if (c != 1 && !(conf && !c)) return usage(); { u32 k; const char *u = c ? v[0] : setting_(conf, "url", &c1); if (!u) return bad("the file has no line  url = \"..\""); k = c ? strlen(u) : quoted_(u); if (k > 500) return fail(c ? u : a[5], 36); memcpy(url, u, k); url[k] = 0; }
	if (curl) file = a[0], data = a[2]; else file = a[0];
	if (data && *data == '@') { u32 k; fd = data[1] == '-' && !data[2] ? 0 : sys(NR_open, data + 1, 0, 0); if (fd < 0) return fail(data + 1, fd); if (!(data = readall(fd, &k, NULL))) return fail("-d", 12); if (fd) sys(NR_close, fd); }
	method = curl && a[1] ? a[1] : curl && f & K_I ? "HEAD" : data ? "POST" : "GET"; quiet = curl ? f & K_s : f & W_q; patient = curl && a[6] ? (int)num(a[6], NULL) * 5 : 75;	/* so many looks of 0.2 s without news */
again:
	b = scratch; h = url; port = "80"; got = want = 0;
	if ((tls = !strncmp(h, "https://", 8))) h += 8, port = "443";
	if (!strncmp(h, "http://", 7)) h += 7;
	if ((path = strchr(h, '/'))) *path = 0;
	if ((q = strchr(h, '#'))) *q = 0;
	p = add(add(b, method), " /"); if (path) { if ((q = strchr(path + 1, '#'))) *q = 0; p = add(p, path + 1); }
	p = add(add(add(p, " HTTP/1.0\r\nHost: "), h), curl ? "\r\nUser-Agent: curl/8 (PicoLinux)\r\nAccept: */*\r\nConnection: close\r\n" : "\r\nUser-Agent: Wget (PicoLinux)\r\nAccept: */*\r\nConnection: close\r\n");
	for (char **x = args; curl && x < v; x++) if (!strcmp(x[0], "-H")) { p = add(add(p, x[1]), "\r\n"); if (strstr(x[1], "ontent-")) typed = 1; }
	for (c1 = conf; p && (c1 = setting_(c1, "header", &q)); c1 = q) { u32 k = quoted_(c1); if (p + k + 3 > scratch + 1000) { p = NULL; break; } if (k > 7 && (!strncmp(c1, "Content-", 8) || !strncmp(c1, "content-", 8))) typed = 1; memcpy(p, c1, k); p = add(p + k, "\r\n"); }	/* a[4] and conf: for the first server only */
	if (a[4]) { char o[140]; u32 l = strlen(a[4]); if (l > 100) return usage(); to64(o, (const u8 *)a[4], l); p = add(add(add(p, "Authorization: Basic "), o), "\r\n"); }
	if (data) { char d[12], *e = d + 11; u32 x = strlen(data); *e = 0; do *--e = '0' + x % 10; while (x /= 10); p = add(add(add(p, typed ? "Content-Length: " : "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: "), e), "\r\n"); }
	if (!(p = add(p, "\r\n"))) return bad("the request is too long");
	n = p - b; if (path) *path = '/';
	{ char host[72]; u32 k = 0; while (h[k] && h[k] != '/' && k < 71) host[k] = h[k], k++; host[k] = 0; if ((q = strchr(host, ':'))) *q = 0, port = q + 1;
	  if ((fd = dial(host, port, line)) < 0) return fail(host, fd) + 3;
	  if (tls && tls_open(fd, line, host, !(f & (curl ? K_k : 4)))) { sys(NR_close, fd); bad(tls_why()); return curl ? 60 : 5; }
	  if (say1(fd, b, n) || (data && say1(fd, data, strlen(data)))) return fail(host, 32); }
	for (n = 0, idle = 0, q = NULL; !q && idle < patient; ) {
		if (n == 1000) { if (!big) big = (char *)sys(NR_mmap2, 0, 12288, 3, 0x22, -1, 0); if (BADPTR(big)) break; memcpy(b = big, scratch, n); }	/* some servers have a lot to say before the page */
		if ((r = hear1(fd, b + n, (b == scratch ? 1000 : 12000) - n, line)) < 0 || n == 12000) break;
		idle = r ? 0 : idle + 1; n += r; b[n] = 0; q = strstr(n - r > 3 ? b + n - r - 3 : b, "\r\n\r\n");
	}
	if (!q || n < 12) { hang(fd); return fail(h, 71); }
	*q = 0; q += 4; code = num(b + 9, NULL);
	for (p = b; (p = strchr(p, '\n')); ) {
		p++;
		if (!strncmp(p + 1, "ontent-", 7) && !strncmp(p + 9, "ength: ", 7)) want = num(p + 16, NULL);
		if (code / 100 == 3 && hops < 5 && (!curl || f & K_L) && !strncmp(p + 1, "ocation: ", 9)) {
			char *e = p + 10; for (r = 0; e[r] && e[r] != '\r' && r < 500; r++) ;
			hang(fd); hops++; e[r] = 0;
			{ u32 k = path ? path - url : strlen(url); if (e[0] != '/' && (strncmp(e, url, k) || (e[k] && e[k] != '/'))) a[4] = NULL, conf = NULL; }	/* -u is for the first server only */
			if (e[0] == '/') { n = path ? path - url : (long)strlen(url); if (n + r > 500) return fail(e, 36); memcpy(url + n, e, r + 1); } else memcpy(url, e, r + 1);
			if (!quiet && !curl) { flush(); ofd = 2; pf("Location: %s\n", url); flush(); ofd = 1; }
			goto again;
		}
	}
	name = file; if (!name && (!curl || f & K_O)) { char *e;	/* the name comes from the address that was asked for, not from where the server sent us */
		if (c) memcpy(url, v[0], strlen(v[0]) + 1); e = strstr(url, "://"); e = e ? e + 3 : url; path = strchr(e, '/'); e = path ? path + 1 : e; if ((p = strchr(e, '?'))) *p = 0; for (name = p = e; path && *p; p++) if (*p == '/') name = p + 1; if (!path || !*name) name = "index.html"; }
	if (curl ? code >= 400 && f & K_f : code != 200 && code != 206) { if ((p = strchr(b, '\r'))) *p = 0; hang(fd); flush(); ofd = 2; pf("%s: the server answered %s\n", me, b + 9); flush(); ofd = 1; return curl ? 22 : 8; }
	if (curl && f & (K_i | K_I)) { ps(b); ps("\r\n\r\n"); flush(); if (f & K_I) { hang(fd); return 0; } }
	if (name && !(name[0] == '-' && !name[1]) && (out = sys(NR_open, name, 01101, 0644)) < 0) { hang(fd); return fail(name, out); }
	bar = !quiet && out != 1 && term(2, NULL);
	t0 = last = seconds10();
	for (p = q, r = b + n - q, idle = 0, b = scratch; r >= 0 && idle < patient && !(want && got >= want); p = b, r = hear1(fd, b, 1000, line)) {
		idle = r ? 0 : idle + 1; got += r; if (r && (n = body(out, p, r))) { fail(out == 1 ? "standard output" : name, n); hang(fd); return 3; }
		if (bar && seconds10() - last >= 5) last = seconds10(), progress(name, got, want, t0);
	}
	hang(fd); if ((n = body(out, NULL, 0))) return fail(name ? name : "standard output", n) + 2;
	if (bar) progress(name, got, want, t0), sys(NR_write, 2, "\n", 1);
	if (!quiet && !curl && out != 1) { flush(); ofd = 2; pf("'%s' saved [%u]\n", name, got); flush(); ofd = 1; }
	return want && got != want ? bad("the transfer ended early") + 3 : 0;
}
/* ---- names and addresses ---- */
static int lookup(const char *name, char *ip)		/* 0 or a negative error */
{
	char q[80] = "look "; u32 n, i; long r; name = hosts(name, ip); n = strlen(name); if (n > 63) return -36;
	memcpy(q + 5, name, n + 1); if ((r = pico(q, NULL, 0)) < 0) return r;
	for (i = 0; i < 100; i++, nap(i < 10 ? 20 : 100)) { if ((r = pico("looked", ip, 20)) < 0) return r; if (ip[0] == '-') return -113; if (ip[0] != 'b') return 0; }
	return -110;
}
long datagram(const char *host, u32 port, const void *d, u32 n)	/* sent, or a negative error; no more than MAXUDP bytes */
{
	char *const ip = scratch + 1880; static const char *for_; char q[244], *p = q + 4; u32 v[2] = { port, n }, i, l; long r; int fd;
	if (for_ != host) { if ((r = lookup(host, ip)) < 0) return r; for_ = host; }
	memcpy(q, "udp ", 4); l = strlen(ip); memcpy(p, ip, l); p += l;
	for (i = 0; i < 2; i++) { char b[11], *e = b + 11; u32 x = v[i]; do *--e = '0' + x % 10; while (x /= 10); *p++ = ' '; memcpy(p, e, b + 11 - e); p += b + 11 - e; }
	*p++ = ':'; if (n > MAXUDP) n = MAXUDP; memcpy(p, d, n);
	if ((fd = sys(NR_open, "/dev/pico", 2, 0)) < 0) return fd;
	r = sys(NR_write, fd, q, p + n - q); sys(NR_close, fd); return r < 0 ? r : (long)n;
}
/* wol: the packet that wakes a computer, six times ff and sixteen times its address */
static int mac(const char *s, u8 *m)
{ int i, k; for (i = 0; i < 6; i++) { u32 x = 0; for (k = 0; k < 2; k++, s++) { int c = *s | 32; if (*s >= '0' && *s <= '9') x = x * 16 + *s - '0'; else if (c >= 'a' && c <= 'f') x = x * 16 + c - 'a' + 10; else return 0; } m[i] = x; if (i < 5 && (*s == ':' || *s == '-')) s++; } return !*s; }
int wol_main(int c, char **v)
{
	u8 b[102]; const char *a[1] = { "255.255.255.255" }; char *l, *e; int i, k, ok; long r; opts(&c, &v, "i:", a);
	if (!c) return usage();
	for (k = 0; k < c; k++) {
		ok = mac(v[k], b + 6);
		if (!ok && (r = load("/etc/ethers", scratch, 4095)) > 0) for (scratch[r] = 0, l = scratch; l && *l && !ok; l = e) {	/* ADDRESS NAME */
			char *n; if ((e = strchr(l, '\n'))) *e++ = 0; for (n = l; *n && *n != ' ' && *n != '\t'; n++) ; if (*n) *n++ = 0; while (*n == ' ' || *n == '\t') n++; ok = !strcmp(n, v[k]) && mac(l, b + 6); }
		if (!ok) return bad("needs an address as 01:23:45:67:89:ab, or a name from /etc/ethers");
		for (i = 0; i < 6; i++) b[i] = 255; for (i = 12; i < 102; i++) b[i] = b[i - 6];
		if ((r = datagram(a[0], 9, b, 102)) < 0) return fail(v[k], r);
	}
	return 0;
}
int nslookup_main(int c, char **v)
{
	char ip[20], *w[8]; int r, i = 0; char *p = scratch; while (c > 1 && (v[1][0] == '+' || v[1][0] == '-' || v[1][0] == '@')) v++, c--; if (c < 2) return usage();
	if (me[0] == 'n' && pico("ifcfg", scratch, 300) > 0) { while (*p && i < 8) { w[i++] = p; if ((p = strchr(p, ' '))) *p++ = 0; else break; } if (i > 4) pf("Server:\t\t%s\n\n", w[4]); }
	if ((r = lookup(v[1], ip)) < 0) return fail(v[1], r);
	pf(me[0] == 'n' ? "Name:\t%s\nAddress: %s\n" : "%s has address %s\n", v[1], ip); return 0;
}
int ping_main(int c, char **v)
{
	const char *a[2] = { NULL, NULL }; char ip[20], q[40] = "ping ", r[40], *p; const char *e; u32 count, every = 1000, seq, sent = 0, got = 0, min = ~0u, max = 0, sum = 0, f = opts(&c, &v, "c:i:nqW:", a), i; long x; u32 set[2] = { 1 << (2 - 1), 0 }; struct ts none = { 0, 0 }; (void)f;
	if (c != 1) return usage();
	count = a[0] ? num(a[0], NULL) : ~0u; if (a[1]) { every = num(a[1], &e) * 1000; if (*e == '.') every += num(e + 1, NULL) * 100; if (every < 100) every = 100; }
	if ((x = lookup(v[0], ip)) < 0) return fail(v[0], x) + 1;
	pf("PING %s (%s) 56 data bytes\n", v[0], ip); flush();
	sys(NR_sigprocmask, 0, set, 0, 8);		/* Ctrl-C ends the loop, then come the totals */
	for (seq = 1; seq <= count; seq++) {
		u32 l = strlen(ip), s = seq; memcpy(q + 5, ip, l); q[5 + l] = ' '; p = r + 11; *p = 0; do *--p = '0' + s % 10; while (s /= 10); memcpy(q + 6 + l, p, strlen(p) + 1);
		if ((x = pico(q, NULL, 0)) < 0) { fail(ip, x); if (sent) break; return 2; }
		sent++;
		for (i = 0; i < every; i += 10) {
			nap(10); if (s != 1 && pico("pinged", r, 40) > 0 && r[0] != '-') { u32 us = num(r, &e), ttl = num(e + 1, NULL); s = 1; got++; sum += us; if (us < min) min = us; if (us > max) max = us; pf("64 bytes from %s: seq=%u ttl=%u time=%u.%03u ms\n", ip, seq, ttl, us / 1000, us % 1000); flush(); if (seq == count) goto end; }
			if (sys(NR_sigtimedwait, set, 0, &none, 8) == 2) goto end;
		}
	}
end:	pf("\n--- %s ping statistics ---\n%u packets transmitted, %u received, %u%% packet loss\n", v[0], sent, got, sent ? (sent - got) * 100 / sent : 0);
	if (got) pf("round-trip min/avg/max = %u.%03u/%u.%03u/%u.%03u ms\n", min / 1000, min % 1000, sum / got / 1000, sum / got % 1000, max / 1000, max % 1000);
	return !got;
}
/* "up IP MASK GATEWAY DNS MAC SIGNAL NETWORK", or down or off instead of up */
static int ifcfg(char **w)
{ int i = 0; char *p = scratch; long r = pico("ifcfg", scratch, 300); if (r < 0) return fail("wlan0", r); for (; i < 8; i++) w[i] = ""; for (i = 0; p && i < 8; i++) { w[i] = p; if (i < 7 && (p = strchr(p, ' '))) *p++ = 0; } return 0; }
static u32 prefix(const char *m) { u32 n = 0, x; for (; ; m++) { for (x = num(m, &m); x & 128; x = x << 1 & 255) n++; if (*m != '.') return n; } }
int ifconfig_main(int c, char **v)
{
	char *w[8]; (void)c; (void)v; if (ifcfg(w)) return 1;
	pf("wlan0: %s  mtu 1500\n", w[0][0] == 'u' ? "UP,BROADCAST,RUNNING,MULTICAST" : "DOWN");
	if (w[0][0] == 'u') pf("        inet %s  netmask %s  gateway %s\n        dns %s  signal %s dBm  network %s\n", w[1], w[2], w[3], w[4], w[6], w[7]);
	if (w[0][0] != 'o') pf("        ether %s\n", w[5]);
	return 0;
}
int ip_main(int c, char **v)
{
	char *w[8]; const char *k; int up, brief = 0; while (c > 1 && v[1][0] == '-') brief |= v[1][1] == 'b', v++, c--; k = c > 1 ? v[1] : "a"; if (ifcfg(w)) return 1;
	up = w[0][0] == 'u';
	if (k[0] == 'r') { if (up) {
		const char *a = w[1], *m = w[2]; u32 n = prefix(w[2]), i; pf("default via %s dev wlan0\n", w[3]);
		for (i = 0; i < 4; i++, a++, m++) { u32 x = num(a, &a) & num(m, &m); pf(i ? ".%u" : "%u", x); }
		pf("/%u dev wlan0 src %s\n", n, w[1]);
	} return 0; }
	if (k[0] != 'a' && k[0] != 'l') return usage();
	if (brief) { pf("wlan0            %s             ", up ? "UP  " : "DOWN"); if (k[0] == 'l') pf("%s\n", w[0][0] != 'o' ? w[5] : ""); else if (up) pf("%s/%u\n", w[1], prefix(w[2])); else pc('\n'); return 0; }
	pf("2: wlan0: <BROADCAST,MULTICAST%s> mtu 1500 state %s\n", up ? ",UP,LOWER_UP" : "", up ? "UP" : "DOWN"); if (w[0][0] != 'o') pf("    link/ether %s\n", w[5]);
	if (up && k[0] == 'a') pf("    inet %s/%u scope global dynamic wlan0\n", w[1], prefix(w[2]));
	return 0;
}
#include "mqtt.c"
#include "mail.c"
