/* news: what each version brought, from /usr/share/news.txt. A login says it once after an update. */
#define NEWS "/usr/share/news.txt"
#define SEEN "/etc/.news"		/* the version whose news somebody has been told */
static int has(const char *p, const char *e, char c) { while (p < e) if (*p++ == c) return 1; return 0; }
static void wrapped(const char *p, const char *e, u32 cols)	/* "- Text" with the lines after the first under it */
{
	u32 x = 2; const char *w = p + 2; int key = 1;
	ps("\033[38;5;204m\xe2\x80\xa2\033[0m ");
	while (w < e) {
		const char *q = w; u32 n = 0;
		while (q < e && *q != ' ') { n += (*q & 0xc0) != 0x80; q++; }
		if (x > 2 && x + 1 + n > cols) { ps("\n  "); x = 2; }
		else if (x > 2) { pc(' '); x++; }
		if (key && x == 2 && has(w, q, ':')) ps("\033[1m");	/* the word before a colon is what it is about */
		for (; w < q; w++) { pc(*w); if (*w == ':' && key) ps("\033[0m"), key = 0; }
		x += n; key = 0;
		while (w < e && *w == ' ') w++;
	}
	pc('\n');
}
static int told_already(void) { char b[24]; long n = load(SEEN, b, sizeof b - 1); if (n < 0) return 0; b[n] = 0; return !strcmp(b, VERSION); }
/* which: NULL the newest, "all", or a number. most: so many lines of it, 0: all */
static int news(const char *which, u32 most)
{
	int fd = sys(NR_open, NEWS, 0, 0), on = 0, any = 0, first = 1; u32 len, room, n = 0, more = 0, cols = width(1); char *b, *p, *e; long all = which && !strcmp(which, "all");
	if (fd < 0) return fail(NEWS, fd);
	b = readall(fd, &len, &room); sys(NR_close, fd); if (!b) return fail(NEWS, 12);
	if (cols < 30) cols = 80;
	if (cols > 96) cols = 96;
	for (p = b; (e = strchr(p, '\n')); p = e + 1) {
		if (*p == '=') {
			*e = 0; on = all || (which ? !strcmp(p + 2, which) : first); first = 0;
			if (on) { if (any) pc('\n'); pf("\033[1;38;5;204mPicoLinux %s\033[0m%s\n", p + 2, !strcmp(p + 2, VERSION) ? "  (on this board)" : ""); any = 1; }
		} else if (on && *p == '-') { if (most && n++ >= most) more++; else wrapped(p, e, cols); }
	}
	sys(NR_munmap, b, room);
	if (!any) { flush(); ofd = 2; pf("news: there is nothing about %s here; news all shows what there is\n", which); flush(); ofd = 1; return 1; }
	if (more) pf("  and %u more: news\n", more);
	return 0;
}
void news_once(void)			/* at a login */
{
	struct proc me_;
	if (told_already() || !term(1, NULL)) return;
	ps("\033[1mNew on this board:\033[0m "); news(NULL, 3); pc('\n'); flush();
	if (!getproc(sys(20), &me_) && me_.tty & 255) store(SEEN, VERSION, strlen(VERSION));	/* the USB console logs in by itself: perhaps nobody has seen it there */
}
int news_main(int c, char **v)
{
	int r; if (c > 2) return usage();
	r = news(c > 1 ? v[1] : NULL, 0); if (c == 1) { ps("\nnews all: the versions before\n"); store(SEEN, VERSION, strlen(VERSION)); }
	return r;
}
