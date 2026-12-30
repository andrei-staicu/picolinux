/* Unpacks what gzip, zip and PNG have in common (RFC 1951): for gzip and tar (pack.c) and for pictures (web/view.c). */
struct z {
	int in, out; u32 got, at, bits, nbits, crc, w; u8 eof, bad; u8 ib[1024];
	u8 *win; u16 lcnt[16], lsym[288], dcnt[16], dsym[32]; int (*sink)(struct z *, const u8 *, u32); void *who;
};
/* two pieces: the kernel finds 32 KB in one more easily than 64 */
static struct z *zopen(void) { struct z *z = (struct z *)more(sizeof *z); if (z && !(z->win = (u8 *)more(32768))) sys(NR_munmap, z, sizeof *z), z = NULL; return z; }
static void __attribute__((unused)) zclose(struct z *z) { sys(NR_munmap, z->win, 32768); sys(NR_munmap, z, sizeof *z); }
static u32 crc(u32 c, const u8 *p, u32 n)
{
	static const u32 t[16] = { 0, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
	for (c = ~c; n--; ) { c ^= *p++; c = c >> 4 ^ t[c & 15]; c = c >> 4 ^ t[c & 15]; }
	return ~c;
}
#ifndef OWN_BYTE
static int byte(struct z *z)
{
	if (z->at == z->got) { long r = z->eof ? 0 : sys(NR_read, z->in, z->ib, sizeof z->ib); if (r <= 0) { z->eof = 1; return -1; } z->got = r; z->at = 0; }
	return z->ib[z->at++];
}
#endif
static u32 take(struct z *z, u32 n)
{
	u32 v; while (z->nbits < n) { int c = byte(z); if (c < 0) { z->bad = 1; c = 0; } z->bits |= (u32)c << z->nbits; z->nbits += 8; }
	v = z->bits & ((1u << n) - 1); z->bits >>= n; z->nbits -= n; return v;
}
static void window(struct z *z) { u32 n = z->w & 32767; if (!n) n = 32768; z->crc = crc(z->crc, z->win, n); if (z->sink(z, z->win, n)) z->bad = 1; }
static void outb(struct z *z, int c) { z->win[z->w++ & 32767] = c; if (!(z->w & 32767)) window(z); }
static void codes(u16 *cnt, u16 *sym, const u8 *len, int n)
{
	u16 o[16]; int i; memset(cnt, 0, 32); for (i = 0; i < n; i++) cnt[len[i]]++;
	cnt[0] = 0; o[1] = 0; for (i = 1; i < 15; i++) o[i + 1] = o[i] + cnt[i];
	for (i = 0; i < n; i++) if (len[i]) sym[o[len[i]]++] = i;
}
static int symbol(struct z *z, const u16 *cnt, const u16 *sym)
{
	int code = 0, first = 0, i = 0, l;
	for (l = 1; l < 16 && !z->bad; l++) { if (!z->nbits) { int c = byte(z); if (c < 0) { z->bad = 1; c = 0; } z->bits = c; z->nbits = 8; } code |= z->bits & 1; z->bits >>= 1; z->nbits--; if (code - cnt[l] < first) return sym[i + code - first]; i += cnt[l]; first = (first + cnt[l]) << 1; code <<= 1; }
	z->bad = 1; return 256;
}
static const u16 lbase[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, dbase[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const u8 lext[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 }, dext[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
static int blocks(struct z *z);
static int inflate(struct z *z)	/* one gzip member after its magic bytes 1f 8b; 0: right */
{
	int fl, i; z->bits = z->nbits = 0;
	if (byte(z) != 8) return 1;
	fl = byte(z); for (i = 0; i < 6; i++) byte(z);
	if (fl & 4) { i = byte(z); i |= byte(z) << 8; while (i-- > 0) byte(z); }
	if (fl & 8) while (byte(z) > 0) ;
	if (fl & 16) while (byte(z) > 0) ;
	if (fl & 2) byte(z), byte(z);
	if (blocks(z)) return 1;
	{ u32 a = take(z, 16), n; a |= take(z, 16) << 16; n = take(z, 16); n |= take(z, 16) << 16; return z->bad || a != z->crc || n != z->w; }
}
static int blocks(struct z *z)	/* what gzip and zip have in common */
{
	int i, last, k; u8 len[320]; z->crc = z->w = z->bits = z->nbits = 0;
	do {
		last = take(z, 1); k = take(z, 2);
		if (k == 0) { u32 n; z->bits = z->nbits = 0; n = take(z, 16); if ((n ^ take(z, 16)) != 0xffff) return 1; while (n-- && !z->bad) outb(z, take(z, 8)); if (z->bad) return 1; continue; }
		if (k == 3) return 1;
		if (k == 1) { for (i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; codes(z->lcnt, z->lsym, len, 288); for (i = 0; i < 30; i++) len[i] = 5; codes(z->dcnt, z->dsym, len, 30); }
		else {
			static const u8 ord[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
			int nl = take(z, 5) + 257, nd = take(z, 5) + 1, nc = take(z, 4) + 4; if (nl > 286 || nd > 30) return 1;
			memset(len, 0, 19); for (i = 0; i < nc; i++) len[ord[i]] = take(z, 3);
			codes(z->lcnt, z->lsym, len, 19);
			for (i = 0; i < nl + nd; ) {
				int s = symbol(z, z->lcnt, z->lsym), r, v = 0; if (z->bad) return 1;
				if (s < 16) { len[i++] = s; continue; }
				if (s == 16) { if (!i) return 1; v = len[i - 1]; r = 3 + take(z, 2); } else r = s == 17 ? 3 + take(z, 3) : 11 + take(z, 7);
				if (i + r > nl + nd) return 1;
				while (r--) len[i++] = v;
			}
			codes(z->lcnt, z->lsym, len, nl); codes(z->dcnt, z->dsym, len + nl, nd);
		}
		for (;;) {
			int s = symbol(z, z->lcnt, z->lsym); u32 l, d; if (z->bad) return 1;
			if (s < 256) { outb(z, s); if (z->bad) return 1; continue; }
			if (s == 256) break;
			if ((s -= 257) > 28) return 1;
			l = lbase[s] + take(z, lext[s]); s = symbol(z, z->dcnt, z->dsym); if (z->bad || s > 29) return 1;
			d = dbase[s] + take(z, dext[s]); if (d > z->w) return 1;
			while (l--) outb(z, z->win[(z->w - d) & 32767]);
			if (z->bad) return 1;
		}
	} while (!last);
	if (z->w & 32767) window(z);
	z->bits >>= z->nbits & 7; z->nbits -= z->nbits & 7; return z->bad;
}
