/* mqtt: publishes and receives messages (version 3.1.1, QoS 0), with the options of mosquitto_pub and mosquitto_sub.
 * Included by net.c. */
#define MQ ((struct { int fd; char line[8]; u32 at, got; } *)(scratch + 1700))	/* at, got: what has come and was not looked at */
#define mfd MQ->fd
#define mline MQ->line
#define mat MQ->at
#define mgot MQ->got
#define MIN_ (scratch + 1088)	/* 512 */
#define MOUT scratch		/* 1088 */
static int mbyte(u32 wait)	/* the next byte; -1 the end, -2 nothing for so many fifths of a second */
{
	long r; while (mat == mgot) { if ((r = hear1(mfd, MIN_, 512, mline)) < 0) return -1; if (r) mgot = r, mat = 0; else if (wait != ~0u && !wait--) return -2; }
	return (u8)MIN_[mat++];
}
static char *mstr(char *p, const char *s, u32 n) { *p++ = n >> 8; *p++ = n; memcpy(p, s, n); return p + n; }
static int msend(int type, const char *b, u32 n) { char h[5]; u32 k = 1, l = n; h[0] = type; do { h[k] = l & 127; if (l >>= 7) h[k] |= 128; k++; } while (l); return say1(mfd, h, k) || say1(mfd, b, n); }
static long mhead(int *type, u32 wait) { int c = mbyte(wait), s = 0; u32 n = 0; if (c < 0) return c; *type = c; do { if ((c = mbyte(50)) < 0) return -1; n |= (c & 127) << s; s += 7; } while (c & 128 && s < 28); return n; }
static int mpublish(const char *topic, const char *m, u32 n, int keep)
{ u32 t = strlen(topic); if (t + n + 2 > 1000) return bad("message too long"); mstr(MOUT, topic, t); memmove(MOUT + 2 + t, m, n); return msend(0x30 | keep, MOUT, 2 + t + n) ? bad("the connection was lost") : 0; }
enum { M_v = 1, M_r = 2, M_l = 4, M_s = 8, M_S = 16 };
int mqtt_main(int c, char **v)
{
	const char *a[8] = { NULL }; char port[8], *p, id[16]; int pub, type, r; long n; u32 f, i, left = ~0u, last; u8 x[4]; struct { int fd; short ev, re; } in = { 0, 1, 0 };
	if (me[1] == 'q') { if (c < 2 || (strcmp(v[1], "pub") && strcmp(v[1], "sub"))) return usage(); pub = v[1][0] == 'p'; v++; c--; } else pub = me[10] == 'p';
	f = opts(&c, &v, "vrlsSh:p:t:m:u:P:C:i:", a);
	if (!a[0]) a[0] = env("MQTT_HOST"); if (!a[0] || !a[2] || (pub && !a[3] && !(f & (M_l | M_s)))) return usage();
	if (!a[1]) a[1] = f & M_S ? "8883" : "1883"; if (strlen(a[1]) > 5) return usage(); memcpy(port, a[1], strlen(a[1]) + 1); if (!strcmp(port, "8883")) f |= M_S;
	if ((mfd = dial(a[0], port, mline)) < 0) return fail(a[0], mfd);
	if (f & M_S && tls_open(mfd, mline, a[0], 1)) { sys(NR_close, mfd); return bad(tls_why()); }
	r = sys(NR_open, "/dev/urandom", 0, 0); sys(NR_read, r, x, 4); sys(NR_close, r); memcpy(id, "pico-", 5); for (i = 0; i < 8; i++) id[5 + i] = "0123456789abcdef"[x[i / 2] >> 4 * (i & 1) & 15]; id[13] = 0; if (a[7]) for (i = 0; i < 15 && (id[i] = a[7][i]); i++) id[i + 1] = 0;
	if (strlen(a[0]) + (a[4] ? strlen(a[4]) : 0) + (a[5] ? strlen(a[5]) : 0) + strlen(a[2]) > 900) return usage();
	p = mstr(MOUT, "MQTT", 4); *p++ = 4; *p++ = 2 | (a[4] ? 128 : 0) | (a[5] ? 64 : 0); *p++ = 0; *p++ = 60; p = mstr(p, id, strlen(id)); if (a[4]) p = mstr(p, a[4], strlen(a[4])); if (a[5]) p = mstr(p, a[5], strlen(a[5]));
	if (msend(0x10, MOUT, p - MOUT) || (n = mhead(&type, 50)) != 2 || type != 0x20) { hang(mfd); return bad("no answer from an MQTT server there"); }
	mbyte(50); r = mbyte(50); if (r) { hang(mfd); return bad(r == 4 || r == 5 ? "wrong name or password (-u and -P)" : "the server refuses"); }
	if (pub) {
		r = 0; if (a[3]) r = mpublish(a[2], a[3], strlen(a[3]), f >> 1 & 1);
		else if (f & M_s) { for (i = 0; i < 700 && (n = sys(NR_read, 0, MOUT + 300 + i, 700 - i)) > 0; i += n) ; r = mpublish(a[2], MOUT + 300, i, f >> 1 & 1); }
		else for (i = 0, last = seconds10(); !r; ) {	/* a message for every line; between them the server hears that we live */
			if (sys(NR_poll, &in, 1, 25000) > 0) { n = sys(NR_read, 0, x, 1); if (n == 1 && x[0] != '\n') { if (i < 700) MOUT[300 + i++] = x[0]; continue; } if (i || n == 1) r = mpublish(a[2], MOUT + 300, i, f >> 1 & 1), last = seconds10(); i = 0; if (n != 1) break; }
			if (seconds10() - last > 250) r = msend(0xc0, NULL, 0), last = seconds10();
		}
		msend(0xe0, NULL, 0); nap(100); hang(mfd); return r;
	}
	if (a[6]) left = num(a[6], NULL);
	MOUT[0] = 0; MOUT[1] = 1; p = mstr(MOUT + 2, a[2], strlen(a[2])); *p++ = 0; msend(0x82, MOUT, p - MOUT);
	for (last = seconds10(); left; ) {
		n = mhead(&type, 5); if (n == -1) { hang(mfd); return bad("the connection was lost"); }
		if (seconds10() - last > 300) { if (msend(0xc0, NULL, 0)) { hang(mfd); return bad("the connection was lost"); } last = seconds10(); }
		if (n < 0) continue;
		if (type >> 4 == 3 && n >= 2) { u32 t = mbyte(50) << 8; t |= mbyte(50); n -= 2; if (t > (u32)n) break; n -= t; for (; t; t--) { r = mbyte(50); if (f & M_v) pc(r); } if (f & M_v) pc(' '); if (type >> 1 & 3) mbyte(50), mbyte(50), n -= 2; for (; n > 0; n--) { if ((r = mbyte(50)) < 0) break; pc(r); } pc('\n'); flush(); left--; continue; }
		if (type == 0x90) { for (r = 0; n > 0; n--) r = mbyte(50); if (r == 0x80) { hang(mfd); return bad("the server refuses this topic"); } continue; }
		while (n-- > 0) mbyte(50);
	}
	msend(0xe0, NULL, 0); hang(mfd); return 0;
}
