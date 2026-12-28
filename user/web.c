/* web: the page at http://pico.local. Core 1 reads the request line, then a Linux
 * session runs `web GET /path LENGTH` with the body on standard input; what it
 * prints is the whole answer. Off until `web on`. Files of your own go to /root/www:
 * they are sent as they are, and those that are executable run and their output is sent. */
#define WWW "/root/www"
int ask(const char *q, char *b, u32 max, int hide);
int img_main(int, char **), digit_main(int, char **); extern int img_raw;
static void head(const char *status, const char *type)
{ pf("HTTP/1.0 %s\r\nContent-Type: %s\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", status, type); flush(); }
static int send_file(const char *path)
{
	long r; int fd = sys(NR_open, path, 0, 0);
	if (fd < 0) return fail(path, fd);
	while ((r = sys(NR_read, fd, scratch, 1024)) > 0) if (sys(NR_write, 1, scratch, r) < 0) break;
	return r < 0;
}
static const char *kind(const char *f)	/* what a browser wants to hear about it */
{
	static const char k[] = "html\0text/html; charset=utf-8\0" "htm\0text/html; charset=utf-8\0" "css\0text/css\0" "js\0text/javascript\0" "json\0application/json\0" "svg\0image/svg+xml\0" "png\0image/png\0" "jpg\0image/jpeg\0" "gif\0image/gif\0" "ico\0image/x-icon\0"
		"pgm\0image/x-portable-graymap\0" "csv\0text/csv\0" "wasm\0application/wasm\0" "gz\0application/gzip\0" "txt\0text/plain; charset=utf-8\0" "md\0text/plain; charset=utf-8\0" "log\0text/plain; charset=utf-8\0", *q, *e;
	for (q = f, e = ""; *q; q++) if (*q == '.') e = q + 1; else if (*q == '/') e = "";
	for (q = k; *q; q += strlen(q) + 1, q += strlen(q) + 1) if (!strcmp(q, e)) return q + strlen(q) + 1;
	return *e ? "application/octet-stream" : "text/plain; charset=utf-8";
}
/* Runs a program for a page, the way CGI does. Lines such as "Content-Type: text/html" may come first, then an
 * empty one; a program that knows nothing of this and just prints is fine too. */
static int cgi(char *file, char *name, const char *method, const char *query, const char *length, int own)	/* own: whose rights it gets */
{
	char *const o = scratch + 1024, *e[24], *a[2], *q; int p[2], pid, n = 0, st = 0, hdr = 0; long r; u32 k = 0, l, i; volatile long err = 0;
	for (i = 0; environ[i] && n < 19; i++) e[n++] = environ[i];
	#define SET(name, val) do { l = strlen(name); if (k + l + strlen(val) < 700) { e[n++] = scratch + 300 + k; memcpy(scratch + 300 + k, name, l); k += l; l = strlen(val) + 1; memcpy(scratch + 300 + k, val, l); k += l; } } while (0)
	SET("REQUEST_METHOD=", method); SET("QUERY_STRING=", query); SET("CONTENT_LENGTH=", length); SET("SCRIPT_NAME=", file + sizeof WWW - 1); e[n] = NULL;
	a[1] = NULL; a[0] = name - 2; name[-2] = '.';	/* ./NAME, from the folder where it lies: www cannot walk through /root */
	if (sys(NR_pipe2, p, 02000000) < 0) return 1;
	/* a page runs as the user www, who may use the pins but can neither read the passwords nor change files; with chmod u+s PAGE as its owner */
	if (!(pid = vfork())) { int log = sys(NR_open, "/dev/kmsg", 1, 0); if (log < 0) log = sys(NR_open, "/dev/null", 1, 0); sys(NR_dup2, p[1], 1); if (log >= 0) sys(NR_dup2, log, 2), sys(NR_close, log);	/* what goes wrong is for dmesg, not for the reader */
		if (sys(201) == 0 && be_user(own) < 0) sys(NR_exit, 126); err = sys(NR_execve, a[0], a, e); sys(NR_exit, 127); }
	sys(NR_close, p[1]); if (err) { head("500 Error", "text/plain"); return fail(a[0], err); }
	for (l = 0; l < 700 && (r = sys(NR_read, p[0], o + l, 700 - l)) > 0; l += r) if (strstr((o[l + r] = 0, o), "\n\n")) { l += r; break; }
	o[l] = 0;
	for (q = o; ((*q | 32) >= 'a' && (*q | 32) <= 'z') || (*q == '-' && q > o); q++) ;
	if (*q == ':' && q > o && strstr(o, "\n\n")) hdr = 1;
	for (; *q && *q != ' '; q++) ;
	if (hdr) {	/* "Status: 404 Not Found" and "Location:" change the first line */
		const char *s = strstr(o, "Status: "), *end = strstr(o, "\n\n"); if (s && s < end) { ps("HTTP/1.0 "); for (s += 8; *s != '\n'; s++) pc(*s); } else ps(strstr(o, "Location: ") && strstr(o, "Location: ") < end ? "HTTP/1.0 302 Found" : "HTTP/1.0 200 OK");
		ps("\r\nConnection: close\r\n"); if (!strstr(o, "ache-")) ps("Cache-Control: no-store\r\n");
		for (i = 0; o + i <= end; i++) { if (o[i] == '\n') pc('\r'); pc(o[i]); } ps("\r\n"); flush(); i++;
	} else { head("200 OK", o[0] == '<' ? "text/html; charset=utf-8" : "text/plain; charset=utf-8"); i = 0; }
	sys(NR_write, 1, o + i, l - i); while ((r = sys(NR_read, p[0], o, 896)) > 0) if (sys(NR_write, 1, o, r) < 0) break;
	sys(NR_close, p[0]); while (sys(NR_wait4, pid, &st, 0, 0) == -4) ; return st != 0;
}
/* Into the folder of a file, step by step; the name that is left, or NULL. Where a folder belongs to a user, it goes on with his
 * rights only: a link that he has put there leads nowhere that he could not go himself. */
static char *into(char *f)
{
	struct stat64 st; char *p = f, *q; if (sys(NR_chdir, "/") < 0) return NULL;
	while (*++p && (q = strchr(p, '/'))) { *q = 0; if (*p && sys(NR_chdir, p) < 0) return NULL; *q = '/'; p = q; if (sys(NR_stat64, ".", &st) < 0 || (!sys(201) && be_user(st.uid) < 0)) return NULL; }
	return p;
}
static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static int own_page(char *p, char **v, const char *q, int dry)	/* a file of /root/www; -1 when there is none */
{
	char *const f = scratch, *o = f + sizeof WWW - 1; struct stat64 st; const char *s = p; int fd; long r;
	memcpy(f, WWW, sizeof WWW); for (; *s && o < f + 240; s++) { if (*s == '%' && hexval(s[1]) >= 0 && hexval(s[2]) >= 0) *o++ = hexval(s[1]) << 4 | hexval(s[2]), s += 2; else *o++ = *s; } *o = 0;
	if (*s || strstr(f, "/.")) return -1;		/* neither .. nor hidden files */
	if (sys(NR_stat64, f, &st) < 0) return -1;
	if (ISDIR(st.mode)) {
		if (o[-1] != '/') { if (dry) return 0; pf("HTTP/1.0 301 Moved\r\nLocation: %s/\r\nConnection: close\r\n\r\n", p); return 0; }
		memcpy(o, "index.html", 11); if (sys(NR_stat64, f, &st) < 0) { memcpy(o, "index.cgi", 10); if (sys(NR_stat64, f, &st) < 0) return -1; }
	}
	if (!ISREG(st.mode)) return -1;
	if (dry) return 0;
	if (!(s = into(f))) return -1;
	if (st.mode & 0111) return cgi(f, (char *)s, v[1], q, v[3], st.mode & 04000 ? st.uid : 33);
	if ((fd = sys(NR_open, s, 0, 0)) < 0) return -1;
	pf("HTTP/1.0 200 OK\r\nContent-Type: %s\r\nContent-Length: %u\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n", kind(f), (u32)st.size); flush();
	if (v[1][0] != 'H') while ((r = sys(NR_read, fd, scratch + 256, 1536)) > 0) if (sys(NR_write, 1, scratch + 256, r) < 0) break;
	return 0;
}
static u32 allowed(void) { char *const b = scratch + 1600; const char *q = b; u32 m = 0; if (load("/etc/web", b, 200) > 0) for (num(q, &q); *q == ' '; ) { u32 p = num(q + 1, &q); if (p < 29 && !(p > 22 && p < 26)) m |= 1u << p; } return m; }
int web_main(int c, char **v)
{
	char *p, *q, *a[16]; int n = 0; long r;
	if (c > 1 && (!strcmp(v[1], "on") || !strcmp(v[1], "off"))) {
		char *w = scratch; n = v[1][1] == 'n'; *w++ = '1'; for (r = 2; r < c && r < 28; r++) { if (v[r][0] < '0' || v[r][0] > '9' || strlen(v[r]) > 2) return usage(); *w++ = ' '; memcpy(w, v[r], strlen(v[r])); w += strlen(v[r]); }
		if ((r = pico(n ? "web 1" : "web 0", NULL, 0)) < 0) return fail("web", r);
		if (n) { { char x[2]; ps(load("/etc/web_password", x, 2) > 0 ? "http://pico.local, with a password\n" : "http://pico.local, open to everybody on this network; web password sets a password\n"); } if (c > 2) ps("whoever opens it can also switch the pins you have named\n"); return store("/etc/web", scratch, w - scratch); }
		sys(NR_unlink, "/etc/web"); return 0;
	}
	if (c > 1 && !strcmp(v[1], "password")) {
		char *const w = scratch, *const again = scratch + 200, *const h = scratch + 400;
		if (c > 2) { if (strcmp(v[2], "off")) return usage(); pico("webopen", NULL, 0); sys(NR_unlink, "/etc/web_password"); ps("the page has no password now\n"); return 0; }
		memcpy(w, "webpw ", 7); if (ask("New password for the web page (6 or more characters, not the one for SSH): ", w + 6, 100, 1) < 6) { ps("too short, nothing changed\n"); return 1; }
		ask("Retype new password: ", again, 100, 1); if (strcmp(w + 6, again)) { ps("they differ, nothing changed\n"); return 1; }
		r = pico(w, h, 65); memset(w, 0, 400); if (r < 0) return fail("web", r); if (strlen(h) != 64 || store("/etc/web_password", h, 64)) return 1;
		ps("The page asks for it from now on; any user name will do. It travels unencrypted, as the page does.\n"); return 0;
	}
	if (c < 4) return usage();
	p = v[2]; if ((q = strchr(p, '?'))) *q++ = 0; else q = p + strlen(p);
	if (strcmp(p, "/") || own_page(p, v, q, 1) < 0) goto system;	/* an index.html of your own takes the first place */
	return own_page(p, v, q, 0);
system:	if (!strcmp(p, "/") || !strcmp(p, "/board")) { head("200 OK", "text/html; charset=utf-8\r\nContent-Encoding: gzip"); return send_file("/usr/share/index.html.gz"); }
	if (!strcmp(p, "/moon")) { head("200 OK", "image/x-portable-graymap"); return send_file("/usr/share/moon.pgm"); }
	if (!strcmp(p, "/status")) {
		struct ts t; int m = centi(); u32 x = 0, i; struct dirent64 *e; char *const d = scratch + 1408; int fd = sys(NR_open, "/proc", 0, 0);
		while ((r = sys(NR_getdents64, fd, d, 512)) > 0) for (i = 0; i < (u32)r; i += e->reclen) e = (void *)(d + i), x += e->name[0] >= '1' && e->name[0] <= '9';
		sys(NR_clock_gettime, 1, &t); head("200 OK", "application/json"); load("/proc/meminfo", buf, BUF);
		pf("{\"temp\":%d,\"free\":%u,\"total\":%u,\"up\":%u,\"ms\":%u,\"procs\":%u", m / 10, field("MemFree"), field("MemTotal"), (u32)t.s, (u32)t.s * 1000 + (u32)t.ns / 1000000, x);
		load("/proc/stat", buf, 256); for (q = buf, i = 0; i < 4 && *q; i++) { while (*q && *q != ' ') q++; while (*q == ' ') q++; }
		pf(",\"idle\":%u,\"in\":%u,\"out\":%u,\"may\":%u", num(q, NULL), ((R32(SIO + 4) & ~R32(SIO + 0x30)) | (R32(SIO + 0x10) & R32(SIO + 0x30))) & 0x1fffffff, R32(SIO + 0x30) & 0x1fffffff, allowed());
		{ struct { u32 type, bs; u64 blocks, bfree, x[4]; u32 y[16]; } f; if (sys(NR_statfs64, "/data", 88, &f) >= 0) pf(",\"disk\":%u,\"disks\":%u", (u32)(f.blocks - f.bfree) * (f.bs / 1024), (u32)f.blocks * (f.bs / 1024)); }
		{ char (*u)[65] = (void *)buf; sys(NR_uname, u); pf(",\"name\":\"%s\",\"version\":\"" VERSION "\"}\n", u[1]); } return 0;
	}
	if ((!strcmp(p, "/pin") || !strcmp(p, "/led") || !strcmp(p, "/tone")) && v[1][0] != 'P') { head("405 Method Not Allowed\r\nAllow: POST", "text/plain"); pf("this changes something, so it has to be sent: curl -d '' 'http://..%s?%s'\n", p, q); return 1; }	/* a link or a picture in a foreign page can only ask */
	if (!strcmp(p, "/pin")) {	/* /pin?15,1 for the pins that `web on 15` has named */
		u32 pin = num(q, (const char **)&q); if (*q != ',' || !(allowed() >> (pin & 31) & 1) || pin > 28) { head("403 Forbidden", "text/plain"); ps("only pins that were named with `web on PIN..`\n"); return 1; }
		a[0] = "gpio"; a[1] = v[2] + 5; *q++ = 0; a[2] = *q == '1' ? "1" : "0"; head("200 OK", "text/plain"); return gpio_main(3, a);
	}
	if (!strcmp(p, "/led")) { r = pico(*q == '1' ? "led 1" : "led 0", NULL, 0); head(r < 0 ? "500 Error" : "200 OK", "text/plain"); return r < 0 ? fail("led", r) : 0; }
	if (!strcmp(p, "/scope")) {	/* /scope?CHANNEL,RATE: "RATE\n", then 1024 samples of 16 bits */
		u32 ch = num(q, (const char **)&q) % 3, rate = *q == ',' ? num(q + 1, NULL) : 50000, k; u16 *b = capture(ch, &rate, &k);
		head(b ? "200 OK" : "500 Error", "application/octet-stream"); if (!b) return 1;
		pf("%u\n", rate); flush(); sys(NR_write, 1, b, 2048); return 0;
	}
	if (!strcmp(p, "/tone")) { a[0] = "pwm"; a[1] = "15"; a[2] = *q > '0' ? q : "off"; a[3] = "50"; head("200 OK", "text/plain"); return pwm_main(*q > '0' ? 4 : 3, a); }
	if (!strcmp(p, "/img") || !strcmp(p, "/digit")) if (be_user(33) < 0) return 1;	/* they read what a stranger sends */
	if (!strcmp(p, "/img")) {	/* /img?blur,edges */
		a[n++] = "img"; a[n++] = "-";
		while (*q && n < 15) { a[n++] = q; if ((q = strchr(q, ','))) *q++ = 0; else break; }
		a[n] = NULL; img_raw = 1; head("200 OK", "image/x-portable-graymap"); return img_main(n, a);
	}
	if (!strcmp(p, "/digit")) { a[0] = "digit"; a[1] = "-"; a[2] = NULL; head("200 OK", "text/plain"); return digit_main(2, a); }
	if ((n = own_page(p, v, q, 0)) >= 0) return n;
	head("404 Not Found", "text/plain"); ps("not found\n"); return 1;
}
