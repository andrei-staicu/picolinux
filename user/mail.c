/* mail: sends a letter through the mail server that you use, over an encrypted connection (SMTP). Included by net.c, after mqtt.c,
 * which has the reading. What it needs to know is in ~/.mail, which only its owner can read: "server smtps://smtp.example.org",
 * "user ..", "password ..", "from ..". The password is in no command, so ps and the logbook do not show it. */
static int mlines(char d, int *can)	/* the answer of the server, of one line or more: 0 when its code begins with this digit */
{
	char l[160]; int c; u32 n; for (;;) {
		for (n = 0; (c = mbyte(150)) >= 0 && c != '\n'; ) if (n < sizeof l - 1 && c >= ' ') l[n++] = c;
		l[n] = 0; if (c < 0) return bad("the mail server does not answer any more");
		if (can && n > 4) { if (strstr(l, "STARTTLS")) *can |= 1; if (strstr(l, "AUTH") && strstr(l, "PLAIN")) *can |= 2; if (strstr(l, "AUTH") && strstr(l, "LOGIN")) *can |= 4; }
		if (n > 3 && l[3] == '-') continue;
		if (l[0] == d) return 0;
		flush(); ofd = 2; pf("mail: the mail server says: %s\n", l); flush(); ofd = 1; return 1;
	}
}
static int mcmd(const char *a, const char *b, const char *c, char want, int *can)
{ char *p = add(add(add(add(MOUT, a), b), c), "\r\n"); if (!p) return bad("too long"); if (say1(mfd, MOUT, p - MOUT)) return bad("the connection was lost"); return mlines(want, can); }
static char *madd64(char *p, const char *s, u32 n) { if (!p || p + n / 3 * 4 + 8 > MOUT + 1000) return NULL; return p + to64(p, (const u8 *)s, n); }
static int mbody(int fd)	/* what it says, in lines of base64 */
{
	u32 n, i, k; long r; char *p; do {
		for (n = 0; n < 456 && (r = sys(NR_read, fd, MIN_ + n, 456 - n)) > 0; n += r) ;
		for (p = MOUT, i = 0; i < n; i += k) { k = n - i < 57 ? n - i : 57; p += to64(p, (u8 *)MIN_ + i, k); *p++ = '\r'; *p++ = '\n'; }
		if (p > MOUT && say1(mfd, MOUT, p - MOUT)) return bad("the connection was lost");
	} while (n == 456);
	return r < 0 ? fail("the text", r) : 0;
}
static int mgood(const char *a) { const char *p = a; int at = 0; for (; *p; p++) { if (*p <= ' ' || *p == '<' || *p == '>' || *p == ',' || (u8)*p > 126) return 0; if (*p == '@') at++; } return at == 1 && a[0] != '@' && p[-1] != '@' && p - a < 100; }
static char *mtwo(char *p, u32 v) { *p++ = '0' + v / 10 % 10; *p++ = '0' + v % 10; return p; }
static char *msubject(char *p, const char *s)	/* as it is, or in pieces of base64 when it has letters that are not ASCII */
{
	u32 n = strlen(s), i, k, plain = 1; for (i = 0; i < n; i++) if ((u8)s[i] < ' ' || (u8)s[i] > 126) plain = 0;
	p = add(p, "Subject: "); if (plain) return add(add(p, s), "\r\n");
	for (i = 0; i < n; i += k) { k = n - i < 45 ? n - i : 45; while (i + k < n && k > 1 && (s[i + k] & 0xc0) == 0x80) k--; p = add(madd64(add(p, i ? " =?UTF-8?B?" : "=?UTF-8?B?"), s + i, k), "?=\r\n"); }
	return n ? p : add(p, "\r\n");
}
static char *mconf(char *b, const char *k)	/* what ~/.mail has for this word, or NULL */
{ u32 n = strlen(k); for (; b && *b; b = strchr(b, 0) + 1) if (!strncmp(b, k, n) && b[n] == ' ') { b += n; while (*b == ' ') b++; return *b ? b : NULL; } return NULL; }
static int msetup(const char *file)
{
	static const char *const q[] = { "server ", "Mail server (Gmail: smtps://smtp.gmail.com): ", "user ", "Your name there, mostly your address (Enter: none): ", "password ", "Password (Gmail, Yahoo, iCloud: an app password, made on their website): ", "from ", "Your address: " };
	int fd, i; u32 n; sys(NR_unlink, file); if ((fd = sys(NR_open, file, 01101, 0600)) < 0) return fail(file, fd);
	for (i = 0; i < 8; i += 2) {
		if (i == 4 && !scratch[300]) continue;
		n = ask(q[i + 1], scratch, 200, i == 4); if (i == 2) scratch[300] = n > 0;
		if ((i == 0 && strncmp(scratch, "smtps://", 8) && strncmp(scratch, "smtp://", 7)) || (i == 6 && !mgood(scratch))) { sys(NR_close, fd); sys(NR_unlink, file); return bad(i ? "this is no address" : "a server begins with smtps:// or smtp://"); }
		if (!n) continue;
		sys(NR_write, fd, q[i], strlen(q[i])); scratch[n++] = '\n'; if (sys(NR_write, fd, scratch, n) != (long)n) { sys(NR_close, fd); sys(NR_unlink, file); return bad("no room on /data"); } memset(scratch, 0, 200);
	}
	sys(NR_close, fd); pf("Kept in %s, which only you can read. Now: echo Hello | mail -s Test YOU@EXAMPLE.ORG\n", file); return 0;
}
int mail_main(int c, char **v)
{
	static const char day[] = "ThuFriSatSunMonTueWed", month[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	const char *a[2] = { NULL }, *home = env("HOME"), *port, *user, *pass, *from, *name = NULL; char file[100], id[18], *conf, *host, *p; u8 x[8]; u32 i, n; int fd, tls, can = 0, r = 1, at = -1; struct ts now; struct when w;
	opts(&c, &v, "s:a:", a); n = home ? strlen(home) : 0; if (!n || n > 90) return bad("no HOME"); memcpy(file, home, n); memcpy(file + n, "/.mail", 7);
	if (c == 1 && !strcmp(v[0], "setup") && !a[0]) return msetup(file);
	if (!c) return usage(); for (i = 0; i < (u32)c; i++) if (!mgood(v[i])) return fail(v[i], 22);
	if ((fd = sys(NR_open, file, 0, 0)) < 0) return bad("not set up yet: mail setup"); conf = readall(fd, &n, NULL); sys(NR_close, fd); if (!conf) return fail(file, 12);
	for (i = 0; i < n; i++) if (conf[i] == '\n' || conf[i] == '\r') conf[i] = 0;
	host = mconf(conf, "server"); user = mconf(conf, "user"); pass = mconf(conf, "password"); from = mconf(conf, "from"); if (!host || !from || !mgood(from)) return bad("~/.mail needs a server and a from: mail setup");
	if ((tls = !strncmp(host, "smtps://", 8))) host += 8; else if (!strncmp(host, "smtp://", 7)) host += 7; else return bad("a server begins with smtps:// or smtp://");
	if ((p = strchr(host, '/'))) *p = 0; if ((p = strchr(host, ':'))) *p = 0, port = p + 1; else port = tls ? "465" : "587";
	if (a[1]) { if ((at = sys(NR_open, a[1], 0, 0)) < 0) return fail(a[1], at); for (name = p = (char *)a[1]; *p; p++) if (*p == '/') name = p + 1; for (p = (char *)name; *p; p++) if ((u8)*p < ' ' || *p == '"' || *p == '\\') return fail(a[1], 22); }
	if (term(0, NULL)) { flush(); ofd = 2; ps("Write the letter; Ctrl-D at the beginning of a line sends it.\n"); flush(); ofd = 1; }
	if ((mfd = dial(host, port, mline)) < 0) return fail(host, mfd); mat = mgot = 0;
	if (tls && tls_open(mfd, mline, host, 1)) { sys(NR_close, mfd); return bad(tls_why()); }
	if (mlines('2', NULL) || mcmd("EHLO ", "pico.local", "", '2', &can)) goto end;
	if (!tls && can & 1) { if (mcmd("STARTTLS", "", "", '2', NULL)) goto end; mat = mgot = 0; if (tls_open(mfd, mline, host, 1)) { bad(tls_why()); goto end; } tls = 1; can = 0; if (mcmd("EHLO ", "pico.local", "", '2', &can)) goto end; }
	if (user) {
		if (!tls) { bad("this server does not encrypt, so it does not get the password"); goto end; }
		u32 k = strlen(user), l = pass ? strlen(pass) : 0; char *b = MIN_; if (k > 120 || l > 120) { bad("name or password is too long"); goto end; }
		if (can & 2 || !(can & 4)) { b[0] = 0; memcpy(b + 1, user, k); b[1 + k] = 0; memcpy(b + 2 + k, pass, l); p = add(madd64(add(MOUT, "AUTH PLAIN "), b, 2 + k + l), "\r\n"); memset(b, 0, 2 + k + l); mat = mgot = 0; if (say1(mfd, MOUT, p - MOUT) || mlines('2', NULL)) goto end; }
		else { char *q; if (mcmd("AUTH LOGIN", "", "", '3', NULL)) goto end; q = add(madd64(MOUT, user, k), "\r\n"); if (say1(mfd, MOUT, q - MOUT) || mlines('3', NULL)) goto end; q = add(madd64(MOUT, pass, l), "\r\n"); if (say1(mfd, MOUT, q - MOUT) || mlines('2', NULL)) goto end; }
		memset(MOUT, 0, 1000);
	}
	if (mcmd("MAIL FROM:<", from, ">", '2', NULL)) goto end; for (i = 0; i < (u32)c; i++) if (mcmd("RCPT TO:<", v[i], ">", '2', NULL)) goto end;
	if (mcmd("DATA", "", "", '3', NULL)) goto end;
	fd = sys(NR_open, "/dev/urandom", 0, 0); sys(NR_read, fd, x, 8); sys(NR_close, fd); for (i = 0; i < 16; i++) id[i] = "0123456789abcdef"[x[i / 2] >> 4 * (i & 1) & 15]; id[16] = 0;
	sys(NR_clock_gettime, 0, &now); when((u32)now.s, "UTC0", &w); n = days(w.y, w.mo, w.d) % 7;
	p = add(add(add(MOUT, "From: <"), from), ">\r\nTo: "); for (i = 0; i < (u32)c; i++) p = add(add(add(p, i ? ",\r\n <" : "<"), v[i]), ">"); p = add(p, "\r\nDate: ");
	if (p && p < MOUT + 900) { memcpy(p, day + 3 * n, 3); p += 3; *p++ = ','; *p++ = ' '; p = mtwo(p, w.d); *p++ = ' '; memcpy(p, month + 3 * (w.mo - 1), 3); p += 3; *p++ = ' '; p = mtwo(mtwo(p, w.y / 100), w.y); *p++ = ' '; p = mtwo(p, w.h); *p++ = ':'; p = mtwo(p, w.mi); *p++ = ':'; p = mtwo(p, w.s); }
	p = add(add(add(p, " +0000\r\nMessage-ID: <"), id), "@pico.local>\r\nMIME-Version: 1.0\r\n");
	if (!p || say1(mfd, MOUT, p - MOUT)) { bad("too many addresses for one letter"); goto end; }
	p = msubject(MOUT, a[0] ? a[0] : "(no subject)"); if (!p) { bad("the subject is too long"); goto end; }
	if (say1(mfd, MOUT, p - MOUT)) goto lost; p = MOUT;
	if (at >= 0) p = add(add(add(add(p, "Content-Type: multipart/mixed; boundary=\"=_"), id), "\"\r\n\r\n--=_"), id), p = add(p, "\r\n");
	p = add(p, "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n"); if (say1(mfd, MOUT, p - MOUT)) goto lost;
	if (mbody(0)) goto end;
	if (at >= 0) {
		p = add(add(add(add(add(add(MOUT, "--=_"), id), "\r\nContent-Type: application/octet-stream; name=\""), name), "\"\r\nContent-Transfer-Encoding: base64\r\nContent-Disposition: attachment; filename=\""), name); p = add(p, "\"\r\n\r\n"); if (!p || say1(mfd, MOUT, p - MOUT)) goto lost;
		if (mbody(at)) goto end; p = add(add(add(MOUT, "--=_"), id), "--\r\n"); if (say1(mfd, MOUT, p - MOUT)) goto lost;
	}
	mat = mgot = 0; if (mcmd(".", "", "", '2', NULL)) goto end;
	r = 0; say1(mfd, "QUIT\r\n", 6); goto end;	/* it has the letter; what it says to this does not matter */
lost:	bad("the connection was lost");
end:	hang(mfd); return r;
}
