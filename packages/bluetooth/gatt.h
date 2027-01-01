/* What a telephone finds here: the board's name and a line in both directions, the service that Nordic's examples began and most serial apps know. */
static const u8 UART[16] = { 0x9e, 0xca, 0xdc, 0x24, 0x0e, 0xe5, 0xa9, 0xe0, 0x93, 0xf3, 0xa3, 0xb5, 0x01, 0x00, 0x40, 0x6e };	/* byte 12: 1 the service, 2 to the board, 3 from it */
static char name_[24] = "PicoLinux"; static u32 mtu = 23; static u8 listening; static void came(const u8 *d, u32 n);
#define MTU 247
static u8 in_[MTU + 8]; static u32 nin;
static void l2cap(int channel, const u8 *d, u32 n)
{
	u8 b[MTU + 4], p[256]; u32 at = 0, all = n + 4; if (handle < 0 || n > MTU) return; b[0] = n; b[1] = n >> 8; b[2] = channel; b[3] = 0; memcpy(b + 4, d, n);
	while (at < all) { u32 k = all - at < chunk ? all - at : chunk; for (int i = 0; !credits && i < 50; i++) if (step(100) < 0) return; if (!credits || handle < 0) return; credits--; p[0] = handle; p[1] = handle >> 8 | (at ? 0x10 : 0); p[2] = k; p[3] = k >> 8; memcpy(p + 4, b + at, k); put(DATA, p, k + 4); at += k; }
}
enum { A_SVC = 0x2800, A_CHAR = 0x2803, H_NAME = 3, H_LOOK = 5, H_RX = 9, H_TX = 11, H_ON = 12, H_LAST = 12 };
static int attr(int h, u8 *v, int *kind)	/* the value of a handle; kind: its type, or -2, -3 for the two of the line */
{
	static const u8 svc[13] = { 0, 1, 0, 0, 0, 0, 2, 3 }, cd[13] = { 0, 0, 1, 0, 2, 0, 0, 0, 3, 0, 4 }; int n;
	if (svc[h]) { *kind = A_SVC; if (svc[h] == 3) { memcpy(v, UART, 16); return 16; } v[0] = svc[h] - 1; v[1] = 0x18; return 2; }
	if (cd[h]) { *kind = A_CHAR; v[0] = cd[h] < 3 ? 2 : cd[h] == 3 ? 12 : 16; v[1] = h + 1; v[2] = 0; if (cd[h] < 3) { v[3] = cd[h] - 1; v[4] = 0x2a; return 5; } memcpy(v + 3, UART, 16); v[15] = cd[h] - 1; return 19; }
	switch (h) { case H_NAME: *kind = 0x2a00; n = strlen(name_); memcpy(v, name_, n); return n; case H_LOOK: *kind = 0x2a01; v[0] = 0x80; v[1] = 0; return 2; case H_RX: *kind = -2; return 0; case H_TX: *kind = -3; return 0; default: *kind = 0x2902; v[0] = listening; v[1] = 0; return 2; }
}
static int same(const u8 *t, u32 n, int kind) { u8 u[16]; if (n == 2) return kind >= 0 && (int)le16(t) == kind; if (kind >= 0) return 0; memcpy(u, UART, 16); u[12] = -kind; return n == 16 && !memcmp(t, u, 16); }
static void att(const u8 *d, u32 n)
{
	static const u8 end[13] = { 0, 5, 0, 0, 0, 0, 6, 12 }; u8 o[MTU], v[24]; u32 k = 0, a, b, h; int kind, l, err = 0, each = 0; if (!n) return;
	a = n >= 3 ? le16(d + 1) : 0; b = n >= 5 ? le16(d + 3) : 0; h = a;
#define FAIL(code) { err = code; goto fail; }
	switch (d[0]) {
	case 0x02: if (n != 3) FAIL(4); o[0] = 3; o[1] = MTU; o[2] = 0; l2cap(4, o, 3); mtu = a < 23 ? 23 : a > MTU ? MTU : a; return;
	case 0x04: if (n != 5) FAIL(4); if (!a || a > b) FAIL(1); o[0] = 5; for (k = 2; h <= b && h <= H_LAST; h++) { attr(h, v, &kind); l = kind < 0 ? 16 : 2; if (each && l != each) break; if (k + 2 + l > mtu) break; each = l; o[1] = l == 2 ? 1 : 2; o[k] = h; o[k + 1] = 0; if (l == 2) o[k + 2] = kind, o[k + 3] = kind >> 8; else memcpy(o + k + 2, UART, 16), o[k + 14] = -kind; k += 2 + l; } if (!each) FAIL(10); break;
	case 0x06: if (n < 7) FAIL(4); if (!a || a > b) FAIL(1); o[0] = 7; k = 1; if (le16(d + 5) == A_SVC) for (; h <= b && h <= H_LAST; h++) { l = attr(h, v, &kind); if (kind == A_SVC && (u32)l == n - 7 && !memcmp(v, d + 7, l) && k + 4 <= mtu) o[k] = h, o[k + 1] = 0, o[k + 2] = end[h], o[k + 3] = 0, k += 4; } if (k == 1) FAIL(10); break;
	case 0x08: case 0x10:
		if (n != 7 && n != 21) FAIL(4); if (!a || a > b) FAIL(1); if (d[0] == 0x10 && !(n == 7 && le16(d + 5) == A_SVC)) FAIL(16); o[0] = d[0] + 1; k = 2;
		for (; h <= b && h <= H_LAST; h++) { int g = d[0] == 0x10 ? 4 : 2; l = attr(h, v, &kind); if (!same(d + 5, n - 5, kind)) continue; if (kind == -2 || kind == -3) { if (!each) FAIL(2); break; } if (each && each != l + g) break; if (k + l + g > mtu) { if (each) break; l = mtu - g - 2; } each = l + g; o[k] = h; o[k + 1] = 0; if (g == 4) o[k + 2] = end[h], o[k + 3] = 0; memcpy(o + k + g, v, l); k += l + g; }
		if (!each) { h = a; FAIL(10); } o[1] = each; break;
	case 0x0a: case 0x0c: if (n != (d[0] == 0x0a ? 3u : 5u)) FAIL(4); if (!h || h > H_LAST) FAIL(1); l = attr(h, v, &kind); if (kind == -2 || kind == -3) FAIL(2); if (d[0] == 0x0a) b = 0; if (b > (u32)l) FAIL(7); o[0] = d[0] + 1; k = 1 + l - b; if (k > mtu) k = mtu; memcpy(o + 1, v + b, k - 1); break;
	case 0x12: case 0x52:
		if (n < 3) FAIL(4); if (!h || h > H_LAST) FAIL(1); if (h != H_RX && h != H_ON) FAIL(3); if (!sm.safe) FAIL(5); if (h == H_ON) { if (n != 5) FAIL(13); listening = d[3] & 1; } else came(d + 3, n - 3); if (d[0] == 0x52) return; o[0] = 0x13; k = 1; break;
	case 0x1e: return;
	default: if (d[0] & 0x40) return; FAIL(6);
	}
	l2cap(4, o, k); return;
fail: if (d[0] == 0x52) return; o[0] = 1; o[1] = d[0]; o[2] = h; o[3] = h >> 8; o[4] = err; l2cap(4, o, 5);
}
static void data(const u8 *d, u32 n)
{
	u32 l, first; if (n < 4 || (int)(le16(d) & 0xfff) != handle || (l = le16(d + 2)) != n - 4) return; first = (d[1] >> 4 & 3) != 1; d += 4; if (first) nin = 0; else if (!nin) return;
	if (nin + l > sizeof in_) { nin = 0; return; } memcpy(in_ + nin, d, l); nin += l; if (nin < 4) return; l = le16(in_); if (nin < l + 4) return; nin = 0; u8 m[sizeof in_]; memcpy(m, in_ + 4, l);
	switch (le16(in_ + 2)) { case 4: att(m, l); break; case 6: smp(m, l); break; case 5: if (l >= 4 && m[0] != 1 && !(m[0] & 1)) { u8 o[6] = { 1, m[1], 2, 0, 0, 0 }; l2cap(5, o, 6); } }
}
