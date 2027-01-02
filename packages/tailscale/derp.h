/* DERP: the relays of a tailnet. They pass packets on by the key of the receiver and cannot read them. [0] is the one where others find us,
 * [1] one where somebody else is at home, while it is needed. `nc -c` does the encryption, as a program of its own at the other end of two pipes. */
static struct derp { int in, out, pid, region, up, web; u32 since, used; u8 key[32], *b; u32 n, skip; } derp[2] = { { -1, -1 }, { -1, -1 } };
static void say_why(const char *f, ...);
static void derp_end(int i) { struct derp *c = &derp[i]; if (c->in >= 0) close(c->in), close(c->out), stop_(c->pid); c->in = c->out = -1; c->up = 0; c->web = 1; c->n = c->skip = 0; c->since = now(); }
static struct region *region_(int id) { int i; for (i = 0; i < nreg; i++) if (reg[i].id == id) return &reg[i]; return NULL; }
static void derp_call(int i, int id)
{
	struct derp *c = &derp[i]; struct region *r = region_(id); char q[200]; int n; derp_end(i); if (!c->b) c->b = later(1700); c->region = id; c->used = now(); if (!r) return; if (pipe_to(r->host, r->port, &c->in, &c->out, &c->pid)) { c->in = -1; return; }
	n = snprintf(q, sizeof q, "GET /derp HTTP/1.1\r\nHost: %s\r\nConnection: Upgrade\r\nUpgrade: DERP\r\n\r\n", r->host); write(c->out, q, n);
}
static void derp_frame(struct derp *c, int type, const void *a, u32 an, const void *d, u32 n)
{ ROOM(u8, b, 1700); if (c->out < 0 || an + n > 1700 - 5) return; b[0] = type; be32(b + 1, an + n); memcpy(b + 5, a, an); memcpy(b + 5 + an, d, n); if (write(c->out, b, 5 + an + n) != (int)(5 + an + n)) derp_end(c - derp); }
static void derp_to(struct peer *p, const u8 *d, u32 n)
{
	struct derp *c = &derp[0]; if (p->via && now() - p->via_at < 60 && derp[p->via - 1].up) c = &derp[p->via - 1];	/* they are there just now */
	else if (p->derp && p->derp != home) { c = &derp[1]; if (c->region != p->derp || c->in < 0) { if (c->in >= 0 && now() - c->used < 20 && c->region != p->derp) return; if (c->in < 0 && c->region == p->derp && now() - c->since < 5) return; derp_call(1, p->derp); } }
	c->used = now(); if (c->up) derp_frame(c, 4, p->key, 32, d, n);
}
static void derp_got(struct derp *c, int type, u8 *d, u32 n)
{
	u8 k[32]; static const char hello[] = "{\"version\":2,\"CanAckPings\":true}"; struct peer *p;
	if (type == 1 && n >= 40 && !memcmp(d, "DERP\xf0\x9f\x94\x91", 8)) { u8 h[32 + 24 + 16 + 40]; u32 l = sizeof hello - 1; memcpy(c->key, d + 8, 32); box_key(k, me_s, c->key); memcpy(h, me_p, 32); noise(h + 32, 24); box_seal(k, h + 32, h + 56, hello, l); derp_frame(c, 2, h, 72 + l, "", 0); if (c == derp) derp_frame(c, 7, "\1", 1, "", 0); }
	else if (type == 3) { c->up = 1; changed = 1; note("relay %d: connected", c->region); }
	else if (type == 5 && n > 32) { if ((p = by_key(d))) { p->via = c - derp + 1; p->via_at = now(); c->used = now(); packet(d + 32, n - 32, 0, 0, p); } }
	else if (type == 0x12 && n == 8) derp_frame(c, 0x13, d, 8, "", 0);
	else if (type == 8 && n >= 32) { if ((p = by_key(d)) && p->via == c - derp + 1) p->via = 0; }
}
static void derp_read(int i)
{
	struct derp *c = &derp[i]; u8 b[1024]; int n = read(c->in, b, sizeof b), at = 0; u32 k, want; if (n <= 0) { note("relay %d: gone", c->region); derp_end(i); changed = 1; return; }
	while (at < n) {
		if (c->web) { c->b[c->n++] = b[at++]; if (c->n >= 4 && !memcmp(c->b + c->n - 4, "\r\n\r\n", 4)) { c->b[c->n] = 0; if (!strstr((char *)c->b, " 101 ")) { note("relay %d: %.60s", c->region, c->b); derp_end(i); return; } c->web = 0; c->n = 0; } else if (c->n > 1200) { derp_end(i); return; } continue; }	/* the web server's answer comes first */
		if (c->skip) { k = c->skip < (u32)(n - at) ? c->skip : (u32)(n - at); c->skip -= k; at += k; continue; }
		want = c->n < 5 ? 5 : 5 + getbe(c->b + 1); if (want > 1700) { c->skip = want - c->n; c->n = 0; continue; } k = want - c->n; if (k > (u32)(n - at)) k = n - at; memcpy(c->b + c->n, b + at, k); c->n += k; at += k;
		if (c->n >= 5 && c->n == 5 + getbe(c->b + 1)) { u32 l = c->n - 5; c->n = 0; derp_got(c, c->b[0], c->b + 5, l); if (c->in < 0) return; }
	}
}
static void derp_timer(void)
{
	static int fails; u32 t = now(); struct derp *c = &derp[0]; if (c->up) fails = 0; if (home && c->in < 0 && t - c->since > 3) { if (++fails > 4 && nreg > 1) { int i; for (i = 0; i < nreg && reg[i].id != home; i++) ; home = reg[(i + 1) % nreg].id; fails = 1; approved &= ~2; note("relay: no way to the last one, now region %d", home); } derp_call(0, home); }	/* a relay that never answers is not a home */ if (c->in >= 0 && !c->up && t - c->used > 30 && t - c->since > 30) derp_end(0);
	c = &derp[1]; if (c->in >= 0 && t - c->used > 90) derp_end(1);
}
