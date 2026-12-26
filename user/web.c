/* web: the page at http://pico.local. Core 1 reads the request line, then a Linux
 * session runs `web GET /path LENGTH` with the body on standard input; what it
 * prints is the whole answer. Off until `web on`. */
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
static int web_main(int c, char **v)
{
	char *p, *q, *a[16]; int n = 0; long r;
	if (c == 2 && (!strcmp(v[1], "on") || !strcmp(v[1], "off"))) {
		n = v[1][1] == 'n';
		if ((r = pico(n ? "web 1" : "web 0", NULL, 0)) < 0) return fail("web", r);
		if (n) { ps("http://pico.local, open to everybody on this network\n"); return store("/data/etc/web", "1", 1); }
		sys(NR_unlink, "/data/etc/web"); return 0;
	}
	if (c < 4) { ps("usage: web on|off   (status, photo filters and digit recognition in a browser)\n"); return 1; }
	p = v[2]; if ((q = strchr(p, '?'))) *q++ = 0; else q = p + strlen(p);
	if (!strcmp(p, "/")) { head("200 OK", "text/html; charset=utf-8\r\nContent-Encoding: gzip"); return send_file("/etc/index.html.gz"); }
	if (!strcmp(p, "/moon")) { head("200 OK", "image/x-portable-graymap"); return send_file("/etc/moon.pgm"); }
	if (!strcmp(p, "/status")) {
		struct ts t; int m = centi(); u32 x = 0, i; struct dirent64 *e; char *const d = scratch + 1408; int fd = sys(NR_open, "/proc", 0, 0);
		while ((r = sys(NR_getdents64, fd, d, 512)) > 0) for (i = 0; i < (u32)r; i += e->reclen) e = (void *)(d + i), x += e->name[0] >= '1' && e->name[0] <= '9';
		sys(NR_clock_gettime, 1, &t); slurp("/proc/meminfo", buf, BUF); head("200 OK", "application/json");
		pf("{\"temp\":%d,\"free\":%u,\"total\":%u,\"up\":%u,\"procs\":%u}\n", m / 10, field("MemFree"), field("MemTotal"), (u32)t.s, x); return 0;
	}
	if (!strcmp(p, "/led")) { r = pico(*q == '1' ? "led 1" : "led 0", NULL, 0); head(r < 0 ? "500 Error" : "200 OK", "text/plain"); return r < 0 ? fail("led", r) : 0; }
	if (!strcmp(p, "/scope")) {	/* /scope?CHANNEL,RATE: "RATE\n", then 1024 samples of 16 bits */
		u32 ch = num(q, (const char **)&q) % 3, rate = *q == ',' ? num(q + 1, NULL) : 50000, k; u16 *b = capture(ch, &rate, &k);
		head(b ? "200 OK" : "500 Error", "application/octet-stream"); if (!b) return 1;
		pf("%u\n", rate); flush(); sys(NR_write, 1, b, 2048); return 0;
	}
	if (!strcmp(p, "/tone")) { a[0] = "pwm"; a[1] = "15"; a[2] = *q > '0' ? q : "off"; a[3] = "50"; head("200 OK", "text/plain"); return pwm_main(*q > '0' ? 4 : 3, a); }
	if (!strcmp(p, "/img")) {	/* /img?blur,edges */
		a[n++] = "img"; a[n++] = "-";
		while (*q && n < 15) { a[n++] = q; if ((q = strchr(q, ','))) *q++ = 0; else break; }
		a[n] = NULL; img_raw = 1; head("200 OK", "image/x-portable-graymap"); return img_main(n, a);
	}
	if (!strcmp(p, "/digit")) { a[0] = "digit"; a[1] = "-"; a[2] = NULL; head("200 OK", "text/plain"); return digit_main(2, a); }
	head("404 Not Found", "text/plain"); ps("not found\n"); return 1;
}
