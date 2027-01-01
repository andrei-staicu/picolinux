/* ssh: the other half of ../boot/ssh.c. curve25519-sha256, ssh-ed25519, chacha20-poly1305@openssh.com, which every
 * OpenSSH since 2014 has. Logs in with /root/.ssh/id_ed25519 (made by ssh-keygen here or elsewhere) or a password.
 * Included by tls.c for its SHA-256. */
enum { S_DISC = 1, S_IGNORE, S_UNIMPL, S_DEBUG, S_SERVICE, S_ACCEPT, S_EXT, S_KEXINIT = 20, S_NEWKEYS, S_ECDH = 30, S_ECDHR, S_AUTH = 50, S_FAIL, S_OK, S_BANNER, S_PKOK = 60, S_REPLY,
	S_GLOBAL = 80, S_GOK, S_GFAIL, S_OPEN = 90, S_OPENED, S_NOTOPEN, S_WINDOW, S_DATA, S_XDATA, S_EOF, S_CLOSE, S_REQ, S_ROK, S_RFAIL };
#define SRX 4096
#define SWIN 16384u
struct sshc {
	int fd, tty; char line[8]; u8 enc, strict, sid_ok, over; const char *why, *host, *user;
	u32 sin, sout, tn, rn, at; u8 kin[64], kout[64], sid[32], seed[64], pub[32], hk[32]; struct hash kh; char vs[256];
	u8 *p, *e;			/* the packet: what of it is unread */
	char **again;			/* folder.c: what to start when the connection is lost */
	u8 rx[SRX + 32], tx[1600], raw[512]; u32 rawn, rawat;
};
static struct sshc *co;
static u32 be32(const u8 *p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void sdie(const char *m) { if (co->tty >= 0) sys(NR_ioctl, co->tty, 0x5402, scratch + 1800); bad(m); if (co->again) sys(NR_execve, "/bin/folder", co->again, environ); sys(NR_exit, 255); }
static void s8(u32 v) { if (co->tn < sizeof co->tx - 40) co->tx[co->tn++] = v; }
static void s32(u32 v) { s8(v >> 24); s8(v >> 16); s8(v >> 8); s8(v); }
static void sraw(const void *d, u32 n) { if (co->tn + n > sizeof co->tx - 40) sdie("too long"); memcpy(co->tx + co->tn, d, n); co->tn += n; }
static void sstr(const void *d, u32 n) { s32(n); sraw(d, n); }
static void stext(const char *s) { sstr(s, strlen(s)); }
static void sbegin(int t) { co->tn = 5; s8(t); }
static void sealed(const u8 *key, u32 seq, u8 *p, u32 n, u8 *mac, int out)	/* 4 bytes of length and n of body */
{ u8 nonce[8] = { 0 }, pk[32], z[32] = { 0 }; put32(nonce + 4, seq); crypto_chacha20_djb(pk, z, 32, key, nonce, 0); if (out) crypto_chacha20_djb(p, p, 4, key + 32, nonce, 0), crypto_chacha20_djb(p + 4, p + 4, n, key, nonce, 1); crypto_poly1305(mac, p, n + 4, pk); }
static void ssend(void)
{
	u8 *t = co->tx; u32 body = co->tn - 5, pad = 8 - (body + (co->enc ? 1 : 5)) % 8, len; if (pad < 4) pad += 8;
	len = 1 + body + pad; put32(t, len); t[4] = pad; memset(t + co->tn, 0, pad); if (co->enc) sealed(co->kout, co->sout, t, len, t + 4 + len, 1), len += 16;
	co->sout++; if (say(co->fd, (char *)t, 4 + len)) sdie("the connection was lost");
}
static int sget(u8 *b, u32 n, int block)	/* n bytes; 0: not one of them is there yet */
{
	u32 k = 0, idle = 0; long r;
	while (k < n) {
		if (co->rawat < co->rawn) { u32 m = co->rawn - co->rawat; if (m > n - k) m = n - k; memcpy(b + k, co->raw + co->rawat, m); co->rawat += m; k += m; continue; }
		if ((r = hear(co->fd, (char *)co->raw, sizeof co->raw, co->line)) < 0) sdie("the other computer has ended the connection");
		co->rawat = 0; co->rawn = r; if (!r && !block && !k) return 0;
		if (!r && ++idle > 300) sdie("no answer");
	}
	return 1;
}
static int srecv(int block)	/* the type of the next packet, co->p behind it; 0 nothing yet */
{
	u8 lb[4], nonce[8] = { 0 }, mac[16]; u32 len;
	for (;;) {
		if (!sget(co->rx, 4, block)) return 0;
		put32(nonce + 4, co->sin); memcpy(lb, co->rx, 4); if (co->enc) crypto_chacha20_djb(lb, lb, 4, co->kin + 32, nonce, 0);
		len = be32(lb); if (len < 5 || len > SRX - 20) sdie("a packet is too long");
		sget(co->rx + 4, len + (co->enc ? 16 : 0), 1);
		if (co->enc) { sealed(co->kin, co->sin, co->rx, len, mac, 0); if (crypto_verify16(mac, co->rx + 4 + len)) sdie("data was changed on the way"); crypto_chacha20_djb(co->rx + 4, co->rx + 4, len, co->kin, nonce, 1); }
		co->sin++; if (co->rx[4] < 4 || co->rx[4] + 2u > len) sdie("bad packet");
		co->p = co->rx + 6; co->e = co->rx + 4 + len - co->rx[4];
		switch (co->rx[5]) {
		case S_IGNORE: case S_DEBUG: case S_UNIMPL: case S_EXT: if (co->strict && !co->enc) sdie("unexpected message"); continue;
		case S_DISC: { u32 n; if (co->e - co->p < 8) sdie("the other computer has ended the connection"); co->p += 4; n = co->p + 4 <= co->e ? be32(co->p) : 0; if (n > (u32)(co->e - co->p) - 4) n = 0; co->p[4 + n] = 0; sdie((char *)co->p + 4); }
		case S_GLOBAL: { u32 n; if (co->e - co->p < 4) continue; n = be32(co->p); if (n < (u32)(co->e - co->p) - 4 && co->p[4 + n]) sbegin(S_GFAIL), ssend(); continue; }
		}
		return co->rx[5];
	}
}
static u32 g32(void) { u32 v; if (co->e - co->p < 4) sdie("bad packet"); v = be32(co->p); co->p += 4; return v; }
static u8 *gstr(u32 *n) { u8 *q; *n = g32(); if (*n > (u32)(co->e - co->p)) sdie("bad packet"); q = co->p; co->p += *n; return q; }
static int among(const char *w)	/* in the next list of names? */
{ u32 n, l = strlen(w), i, k; u8 *q = gstr(&n); for (i = 0; i < n; i = k + 1) { for (k = i; k < n && q[k] != ','; k++) ; if (k - i == l && !memcmp(q + i, w, l)) return 1; } return 0; }
static void hstr(const void *d, u32 n) { u8 l[4]; put32(l, n); hadd(&co->kh, l, 4); hadd(&co->kh, d, n); }
static void entropy(u8 *b, u32 n) { int fd = sys(NR_open, "/dev/urandom", 0, 0); if (fd < 0 || sys(NR_read, fd, b, n) != (long)n) sdie("no random numbers"); sys(NR_close, fd); }
u32 to64(char *o, const u8 *d, u32 n)
{ static const char T64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; u32 k = 0, i; for (i = 0; i < n; i += 3) { u32 v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0); o[k++] = T64[v >> 18]; o[k++] = T64[v >> 12 & 63]; o[k++] = i + 1 < n ? T64[v >> 6 & 63] : '='; o[k++] = i + 2 < n ? T64[v & 63] : '='; } o[k] = 0; return k; }
static u32 from64(u8 *o, const char *s, u32 max)	/* blanks and line ends are passed over */
{ u32 a = 0, bits = 0, n = 0; int c; for (; *s && *s != '-' && *s != '=' && n < max; s++) { c = *s; c = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 71 : c >= '0' && c <= '9' ? c + 4 : c == '+' ? 62 : c == '/' ? 63 : -1; if (c < 0) continue; a = a << 6 | c; if ((bits += 6) >= 8) bits -= 8, o[n++] = a >> bits; } return n; }
static int question(const char *q, char *b, u32 max, int hide)	/* asks at the terminal, even when standard input is a file */
{
	int fd = sys(NR_open, "/dev/tty", 2, 0); struct termios t, was; long r; if (fd < 0 || !term(fd, &t)) return -1;
	was = t; t.l |= 3; t.i |= 256; if (hide) t.l &= ~8; sys(NR_ioctl, fd, 0x5402, &t); flush(); ofd = fd; ps(q); flush(); r = sys(NR_read, fd, b, max - 1); if (hide) pc('\n'); flush(); ofd = 1; sys(NR_ioctl, fd, 0x5402, &was); sys(NR_close, fd);
	if (r < 0) r = 0; while (r && (b[r - 1] == '\n' || b[r - 1] == '\r')) r--; b[r] = 0; return r;
}
#define KEYHEAD "\0\0\0\x0bssh-ed25519\0\0\0\x20"
static void known(int yes)	/* is this the computer it was the last time? */
{
	static const char file[] = "/root/.ssh/known_hosts"; char b[72], *l = (char *)co->tx, *q, *e; u8 k[51], h[32]; struct hash s; u32 n = strlen(co->host); int fd; char *all;
	memcpy(k, KEYHEAD, 19); memcpy(k + 19, co->hk, 32); to64(b, k, 51);
	if ((fd = sys(NR_open, file, 0, 0)) >= 0) {
		u32 x; all = readall(fd, &x, NULL); sys(NR_close, fd);
		for (q = all; q && *q; q = e) { for (e = q; *e && *e != '\n'; e++) ; if (*e) *e++ = 0; if (strncmp(q, co->host, n) || q[n] != ' ') continue; if (strstr(q, b)) return;
			bad("THE KEY OF THIS COMPUTER HAS CHANGED since the last visit. Either it was set up again, or somebody\nis pretending to be it. If you know why, remove its line from /root/.ssh/known_hosts."); sys(NR_exit, 255); }
	}
	hinit(&s); hadd(&s, k, 51); hend(&s, h); to64(l, h, 32); l[43] = 0;
	if (!yes) {
		char a[8]; memmove(l + 200, l, 44); flush(); ofd = 2; pf("%s is new here. Its ed25519 key has the fingerprint SHA256:%s\n", co->host, l + 200); flush(); ofd = 1;
		if (question("Do you trust it (yes/no)? ", a, 8, 0) < 1 || a[0] != 'y') { bad("not trusted; -y accepts a new computer without asking"); sys(NR_exit, 255); }
	}
	sys(NR_mkdir, "/root/.ssh", 0700); if ((fd = sys(NR_open, file, 02101, 0600)) < 0) { fail(file, fd); return; }
	flush(); ofd = fd; pf("%s ssh-ed25519 %s\n", co->host, b); flush(); ofd = 1; sys(NR_close, fd);
}
#define SIDENT "SSH-2.0-PicoLinux_" VERSION
static void kex(int yes, int theirs)	/* theirs: their KEXINIT is already in rx, a new round of keys */
{
	u8 ck[32], sk[32], pk[32], k[32], mk[37], h[32], sig[64], *q; u32 n, i, m = 0; int j;
	hinit(&co->kh); hstr(SIDENT, strlen(SIDENT)); hstr(co->vs, strlen(co->vs));
	sbegin(S_KEXINIT); entropy(ck, 16); sraw(ck, 16); stext("curve25519-sha256,curve25519-sha256@libssh.org,ext-info-c,kex-strict-c-v00@openssh.com"); stext("ssh-ed25519");
	for (j = 0; j < 2; j++) stext("chacha20-poly1305@openssh.com"); for (j = 0; j < 2; j++) stext("hmac-sha2-256"); for (j = 0; j < 2; j++) stext("none"); stext(""); stext(""); s8(0); s32(0);
	hstr(co->tx + 5, co->tn - 5); ssend(); if (!theirs && srecv(1) != S_KEXINIT) sdie("unexpected message");
	hstr(co->rx + 5, co->e - co->rx - 5);
	co->p += 16; q = co->p; j = among("curve25519-sha256"); co->p = q; if (!co->sid_ok) co->strict = among("kex-strict-s-v00@openssh.com"), co->p = q; j |= among("curve25519-sha256@libssh.org");
	j &= among("ssh-ed25519"); j &= among("chacha20-poly1305@openssh.com"); j &= among("chacha20-poly1305@openssh.com"); if (!j) sdie("the other computer has no curve25519, ssh-ed25519 or chacha20-poly1305");
	entropy(sk, 32); crypto_x25519_public_key(pk, sk); sbegin(S_ECDH); sstr(pk, 32); ssend();
	if (srecv(1) != S_ECDHR) sdie("unexpected message");
	q = gstr(&n); if (n != 51 || memcmp(q, KEYHEAD, 19)) sdie("its key is not ssh-ed25519"); memcpy(co->hk, q + 19, 32); hstr(q, 51); hstr(pk, 32);
	q = gstr(&n); if (n != 32) sdie("bad key"); hstr(q, 32); crypto_x25519(k, sk, q); for (i = 0, j = 0; i < 32; i++) j |= k[i]; if (!j) sdie("bad key");
	for (i = 0; i < 32 && !k[i]; i++) ; if (k[i] & 128) mk[4] = 0, m = 1;
	memcpy(mk + 4 + m, k + i, 32 - i); m += 32 - i; put32(mk, m); m += 4; hadd(&co->kh, mk, m); hend(&co->kh, h);
	q = gstr(&n); if (n != 83 || memcmp(q, "\0\0\0\x0bssh-ed25519\0\0\0\x40", 19)) sdie("bad signature"); memcpy(sig, q + 19, 64);
	if (crypto_ed25519_check(sig, co->hk, h, 32)) sdie("the other computer cannot prove who it is");
	if (!co->sid_ok) { known(yes); memcpy(co->sid, h, 32); co->sid_ok = 1; }
	sbegin(S_NEWKEYS); ssend(); if (srecv(1) != S_NEWKEYS) sdie("unexpected message");
	for (j = 0; j < 2; j++) { u8 *o = j ? co->kin : co->kout, x = 'C' + j; struct hash s; hinit(&s); hadd(&s, mk, m); hadd(&s, h, 32); hadd(&s, &x, 1); hadd(&s, co->sid, 32); hend(&s, o); hinit(&s); hadd(&s, mk, m); hadd(&s, h, 32); hadd(&s, o, 32); hend(&s, o + 32); }
	co->enc = 1; if (co->strict) co->sin = co->sout = 0;
	memset(sk, 0, 32); memset(k, 0, 32); memset(mk, 0, 37);
}
/* ---- logging in ---- */
static int identity(const char *f)	/* reads id_ed25519, a key file of OpenSSH without a passphrase */
{
	char *b = (char *)co->rx; u8 *o = co->tx; long r = load(f, b, SRX); u32 n, i; char *p; if (r <= 0) return 0;
	if (!(p = strstr(b, "OPENSSH PRIVATE KEY-----"))) return bad("the key file is of another kind"), 0;
	n = from64(o, p + 24, 1500); if (n < 60 || memcmp(o, "openssh-key-v1\0\0\0\0\4none", 23)) return bad("the key file has a passphrase; ssh-keygen here makes one without"), 0;
	for (i = 60; i + 120 < n + 1; i++) if (!memcmp(o + i, KEYHEAD, 19) && be32(o + i + 51) == 64) { memcpy(co->seed, o + i + 55, 64); memcpy(co->pub, o + i + 19, 32); return 1; }
	return bad("the key file is not ed25519"), 0;
}
static void aabout(const char *method) { sbegin(S_AUTH); stext(co->user); stext("ssh-connection"); stext(method); }
static int answered(void)	/* 1 in; 0 refused; else the message */
{ int t; while ((t = srecv(1)) == S_BANNER) { u32 n; u8 *q = gstr(&n); sys(NR_write, 2, q, n); } return t == S_OK ? 1 : t == S_FAIL ? 0 : t; }
static int login(const char *key, int none)
{
	int r, i; char pw[100], q[100]; u8 sig[64], *t = co->tx; u32 n;
	sbegin(S_SERVICE); stext("ssh-userauth"); ssend(); if (srecv(1) != S_ACCEPT) sdie("unexpected message");
	if (identity(key)) {
		aabout("publickey"); s8(1); stext("ssh-ed25519"); s32(51); sraw(KEYHEAD, 19); sraw(co->pub, 32);
		n = co->tn - 5; memmove(t + 700, t + 5, n); put32(t + 664, 32); memcpy(t + 668, co->sid, 32); crypto_ed25519_sign(sig, co->seed, t + 664, 36 + n);
		s32(83); sraw("\0\0\0\x0bssh-ed25519\0\0\0\x40", 19); sraw(sig, 64); ssend(); if (answered() == 1) return 1;
	}
	if (none) sdie("the key was refused");
	for (i = 0; i < 3; i++) {
		n = strlen(co->user); if (n + strlen(co->host) > 80) return 0;
		memcpy(q, co->user, n); q[n++] = '@'; memcpy(q + n, co->host, strlen(co->host)); n += strlen(co->host); memcpy(q + n, "'s password: ", 14);
		if ((r = question(q, pw, sizeof pw, 1)) < 0) sdie("no key fits, and there is no terminal to ask for a password");
		aabout("password"); s8(0); stext(pw); ssend(); r = answered();
		if (!r) {	/* some servers only know the other way of asking */
			aabout("keyboard-interactive"); stext(""); stext(""); ssend(); r = answered();
			while (r == S_PKOK) { u32 k; gstr(&n); gstr(&n); gstr(&n); k = g32(); sbegin(S_REPLY); s32(k); while (k--) stext(pw); ssend(); r = answered(); }
		}
		memset(pw, 0, sizeof pw); if (r == 1) return 1;
		flush(); ofd = 2; ps("Permission denied, please try again.\n"); flush(); ofd = 1;
	}
	return 0;
}
static u32 oursize(void) { u16 w[4] = { 0 }; sys(NR_ioctl, 1, 0x5413, w); return (w[1] ? w[1] : 80) << 16 | (w[0] ? w[0] : 24); }
static void sopen(char *h, const char *port, const char *user, const char *key, int yes, int none)	/* connects and logs in, or ends the program */
{
	int i, fd; u32 n; co->user = user ? user : "root"; if (strchr(h, '@')) { co->user = h; h = strchr(h, '@'); *h++ = 0; } co->host = h;
	if ((co->fd = fd = dial(h, port, co->line)) < 0) { if (co->again) sdie("it does not answer"); fail(h, fd); sys(NR_exit, 255); }
	if (say(fd, SIDENT "\r\n", strlen(SIDENT) + 2)) sys(NR_exit, 255);
	for (i = 0; i < 20; i++) { for (n = 0; ; ) { u8 ch; sget(&ch, 1, 1); if (ch == '\n') break; if (n < sizeof co->vs - 1) co->vs[n++] = ch; } if (n && co->vs[n - 1] == '\r') n--; co->vs[n] = 0; if (!strncmp(co->vs, "SSH-", 4)) break; }
	if (strncmp(co->vs, "SSH-2.0-", 8) && strncmp(co->vs, "SSH-1.99-", 9)) sdie("there is no SSH there");
	kex(yes, 0); if (!login(key ? key : "/root/.ssh/id_ed25519", none)) sdie("Permission denied");
}
int ssh_main(int c, char **v)
{
	const char *a[7] = { NULL, NULL, NULL, NULL, NULL, NULL, NULL }, *port, *cmd = NULL; u32 f, n, win = SWIN, theirs = 0, peer = 0, max = 0, size = 0, since = 0; int i, t, pty, open = 1, fd, out = 255, bol = 1, closing = 0; long r; struct { int fd; short ev, re; } p[2]; struct termios was, raw_; char *h;
	{ int k; for (k = 1; k < c && v[k][0] == '-' && v[k][1]; k++) if (!v[k][2] && strchr("piol", v[k][1])) k++; if (k < c) { char *x = v[k]; for (i = k; i > 1; i--) v[i] = v[i - 1]; v[1] = x; h = v[1]; v++; c--; } else return usage(); }	/* options come before the name; what follows is the command */
	{ char **w = v; int m = c, k = 1; for (; k < c && v[k][0] == '-' && v[k][1]; k++) if (!v[k][2] && strchr("piol", v[k][1])) k++; { char *keep = v[k < c ? k : c]; v[k < c ? k : c] = NULL; m = k < c ? k : c; f = opts(&m, &w, "tTyqNp:i:o:l:", a); v[k < c ? k : c] = keep; } v += k; c -= k; }
	port = a[0] ? a[0] : "22"; r = sys(NR_mmap2, 0, sizeof *co, 3, 0x22, -1, 0); if (BADPTR(r)) return fail("ssh", 12); co = (struct sshc *)r; co->tty = -1;
	if (c > 0) { for (n = 0, i = 0; i < c; i++) { u32 l = strlen(v[i]); if (n + l > 1000) return bad("the command is too long"); memcpy(scratch + n, v[i], l); n += l; scratch[n++] = ' '; } scratch[n - 1] = 0; cmd = scratch; }
	pty = !(f & 2) && (f & 1 || !cmd) && term(0, NULL);
	sopen(h, port, a[3], a[1], !!(f & 4) || (a[2] && strstr(a[2], "=no")), a[2] && strstr(a[2], "BatchMode=yes")); fd = co->fd;
	sbegin(S_OPEN); stext("session"); s32(0); s32(SWIN); s32(2048); ssend(); if (srecv(1) != S_OPENED) sdie("it opens no session");
	g32(); peer = g32(); theirs = g32(); max = g32(); if (max > 1000) max = 1000;
	if (pty) { const char *e = env("TERM"); size = oursize(); sbegin(S_REQ); s32(peer); stext("pty-req"); s8(0); stext(e ? e : "xterm"); s32(size >> 16); s32(size & 0xffff); s32(0); s32(0); sstr("", 0); ssend(); }
	sbegin(S_REQ); s32(peer); stext(cmd ? "exec" : "shell"); s8(1); if (cmd) stext(cmd); ssend();
	if (pty) { term(0, &was); raw_ = was; raw_.l = 0; raw_.i = 0; raw_.o &= ~1; raw_.cc[6] = 1; raw_.cc[5] = 0; sys(NR_ioctl, 0, 0x5402, &raw_); co->tty = 0; memcpy(scratch + 1800, &was, sizeof was); }
	p[0].fd = fd; p[1].fd = 0; p[0].ev = p[1].ev = 1;
	while (!closing) {
		if (co->rawat == co->rawn && sys(NR_poll, p, open && theirs ? 2 : 1, 400) < 0) break;
		if (open && theirs && co->rawat == co->rawn && p[1].re) {
			u32 k = theirs < max ? theirs : max; r = sys(NR_read, 0, scratch + 1024, k > 700 ? 700 : k);
			if (r <= 0) { open = 0; sbegin(S_EOF); s32(peer); ssend(); }
			else { if (pty && bol && r > 1 && scratch[1024] == '~' && scratch[1025] == '.') break; if (pty && bol && r == 1 && scratch[1024] == '~') { bol = 2; continue; } if (bol == 2 && scratch[1024] == '.') break;
				sbegin(S_DATA); s32(peer); s32(r + (bol == 2)); if (bol == 2) s8('~'); sraw(scratch + 1024, r); ssend(); theirs -= r + (bol == 2); bol = scratch[1024 + r - 1] == '\r' || scratch[1024 + r - 1] == '\n'; }
			p[1].re = 0; if (!p[0].re) continue;
		}
		if (pty && ++since % 4 == 0 && oursize() != size) { size = oursize(); sbegin(S_REQ); s32(peer); stext("window-change"); s8(0); s32(size >> 16); s32(size & 0xffff); s32(0); s32(0); ssend(); }
		if (co->rawat == co->rawn && !p[0].re) { char l[16]; if (pico(co->line, l, 16) >= 0 && l[0] == 'o') continue; }
		if (!(t = srecv(0))) continue;
		if (t == S_DATA || t == S_XDATA) { u8 *q; g32(); if (t == S_XDATA) g32(); q = gstr(&n); say(t == S_DATA ? 1 : 2, (char *)q, n); win -= n; if (win < SWIN / 2) { sbegin(S_WINDOW); s32(peer); s32(SWIN - win); ssend(); win = SWIN; } }
		else if (t == S_WINDOW) g32(), theirs += g32();
		else if (t == S_REQ) { u8 *q; g32(); q = gstr(&n); co->p++; if (n == 11 && !memcmp(q, "exit-status", 11)) out = g32(); }
		else if (t == S_RFAIL) out = 255, closing = 1;
		else if (t == S_CLOSE) closing = 1;
		else if (t == S_KEXINIT) kex(1, 1);
	}
	if (co->tty >= 0) sys(NR_ioctl, 0, 0x5402, &was);
	sbegin(S_CLOSE); s32(peer); ssend(); sbegin(S_DISC); s32(11); stext("bye"); stext(""); ssend(); sys(NR_close, fd); if (!closing) bad("connection closed"); return out;
}
int keygen_main(int c, char **v)	/* makes /root/.ssh/id_ed25519 and .pub, as OpenSSH does */
{
	const char *a[3] = { NULL, NULL, NULL }; u32 f = opts(&c, &v, "yqf:t:C:", a), n; char *b = scratch, path[100], *u; u8 seed[64], pub[32], *o = (u8 *)scratch + 900, *q; const char *file = a[0] ? a[0] : "/root/.ssh/id_ed25519", *why; struct stat64 st; int fd;
	if (a[1] && strcmp(a[1], "ed25519")) return bad("only ed25519 here"); if (strlen(file) > 90) return fail(file, 36);
	if (a[2]) why = a[2]; else { char (*w)[65] = (void *)(scratch + 1200); sys(NR_uname, w); u = w[1]; n = strlen(u); memmove(scratch + 1205, u, n + 1); memcpy(scratch + 1200, "root@", 5); why = scratch + 1200; } if (strlen(why) > 60) return usage();
	if (!(f & 1) && sys(NR_stat64, file, &st) >= 0) { pf("%s exists already; its public key:\n", file); memcpy(path, file, strlen(file)); memcpy(path + strlen(file), ".pub", 5); if (load(path, b, 200) > 0) ps(b); return 1; }
	if (f & 1) { co = (struct sshc *)sys(NR_mmap2, 0, sizeof *co, 3, 0x22, -1, 0); if (BADPTR(co)) return fail(me, 12); if (!identity(file)) return 1; memcpy(pub, co->pub, 32); }
	else {
		char hx[72]; if (pico("newkey", hx, 65) < 64) return bad("no random numbers"); fd = sys(NR_open, "/dev/urandom", 0, 0); if (fd < 0 || sys(NR_read, fd, seed, 32) != 32) return bad("no random numbers"); sys(NR_close, fd); hmac(seed, seed, hx, 64);
		{ u8 sk[64]; crypto_ed25519_key_pair(sk, pub, seed); memcpy(seed, sk, 64); }
		sys(NR_mkdir, "/root/.ssh", 0700); q = o; memcpy(q, "openssh-key-v1\0\0\0\0\4none\0\0\0\4none\0\0\0\0\0\0\0\1\0\0\0\x33", 43); q += 43; memcpy(q, KEYHEAD, 19); memcpy(q + 19, pub, 32); q += 51;
		{ u8 *l = q, *z; q += 4; z = q; memcpy(q, hx, 4); memcpy(q + 4, hx, 4); q += 8; memcpy(q, KEYHEAD, 19); memcpy(q + 19, pub, 32); q += 51; memcpy(q, "\0\0\0\x40", 4); memcpy(q + 4, seed, 64); q += 68; put32(q, strlen(why)); memcpy(q + 4, why, strlen(why)); q += 4 + strlen(why); for (n = 1; (q - z) % 8; ) *q++ = n++; put32(l, q - z); }
		n = q - o; if ((fd = sys(NR_open, file, 01301, 0600)) < 0) return fail(file, fd);
		ofd = fd; ps("-----BEGIN OPENSSH PRIVATE KEY-----\n"); { u32 i; for (i = 0; i < n; i += 48) { char l[68]; to64(l, o + i, n - i < 48 ? n - i : 48); pf("%s\n", l); } } ps("-----END OPENSSH PRIVATE KEY-----\n"); flush(); ofd = 1; sys(NR_close, fd); memset(seed, 0, 64); memset(o, 0, n);
	}
	memcpy(o, KEYHEAD, 19); memcpy(o + 19, pub, 32); to64(b, o, 51);
	if (!(f & 1)) { memcpy(path, file, strlen(file)); memcpy(path + strlen(file), ".pub", 5); if ((fd = sys(NR_open, path, 01101, 0644)) < 0) return fail(path, fd); ofd = fd; pf("ssh-ed25519 %s %s\n", b, why); flush(); ofd = 1; sys(NR_close, fd); pf("Your key is in %s. Its public half goes to ~/.ssh/authorized_keys of other computers:\n", file); }
	pf("ssh-ed25519 %s %s\n", b, why); return 0;
}
