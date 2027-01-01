/* update: checks the packed image of a new version, tells the boot stage where in flash its pieces lie, and restarts.
 * The boot stage does the rest (../boot/update.c). Part of pkg.c. */
#include "../boot/update.h"
#define UP "/data/.update"
#define FLASHED(o) ((const u8 *)(0x10000000 + (o)))
struct node { u32 pos, len, ver, at; };		/* a piece of the file, as JFFS2 keeps it */
static u32 crc_(u32 c, const u8 *p, u32 n, const u32 *t) { while (n--) c ^= *p++, c = c >> 4 ^ t[c & 15], c = c >> 4 ^ t[c & 15]; return c; }
static u32 le(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
#define WINDOW 0x20000u				/* the flash is searched once for each of these, so that the list of pieces fits in a page */
#define MOST 256
static int stage(u32 ino, u32 size, struct stage *s, struct node *n)	/* 0, or why not */
{
	u32 o, k, i, pos, best, base, t[16], c; int m;
	for (i = 0; i < 16; i++) { for (c = i, m = 0; m < 4; m++) c = c >> 1 ^ (c & 1 ? 0xedb88320 : 0); t[i] = c; }
	memset(s, 0, sizeof *s); c = ~0u;
	for (pos = base = 0; pos < size; base += WINDOW) {
		for (k = 0, o = 0x200000; o < 0x3f0000 - 68; ) {
			const u8 *p = FLASHED(o); u32 w = *(const u32 *)p, h[2] = { w | 0x20000000, le(p + 4) }, len = h[1];	/* a node that counts no more has lost this bit; it is passed over as a whole, since a file that somebody has removed may look like nodes inside */
			if ((w & 0xffff) != 0x1985 || len < 12 || len > 0x3f0000 - o || crc_(0, (u8 *)h, 8, t) != le(p + 8)) { o += 4; continue; }
			if (w >> 16 == 0xe002 && len >= 68 && le(p + 12) == ino && le(p + 52) && le(p + 44) - base < WINDOW) {	/* valid, of this file, not empty */
				if (p[56] || le(p + 48) != le(p + 52) || le(p + 52) > len - 68 || k == MOST) return 1;	/* packed by JFFS2: not with our settings */
				n[k].pos = le(p + 44); n[k].len = le(p + 52); n[k].ver = le(p + 16); n[k++].at = o + 68;
			}
			o += (len + 3) & ~3u;
		}
		while (pos < size && pos < base + WINDOW) {
			u32 end; for (best = ~0u, i = 0; i < k; i++) if (n[i].pos <= pos && pos < n[i].pos + n[i].len && (best == ~0u || n[i].ver > n[best].ver)) best = i;
			if (best == ~0u || s->n == PIECES) return 1;
			end = n[best].pos + n[best].len; if (end > size) end = size; if (end - pos > 4092) end = pos + 4092;	/* 12 bits, and the next one begins at a word */
			for (i = 0; i < k; i++) if (n[i].ver > n[best].ver && n[i].pos > pos && n[i].pos < end) end = n[i].pos;	/* a newer one begins here */
			o = n[best].at + pos - n[best].pos; if (o & 3) return 1;	/* places are kept in words */
			c = crc_(c, FLASHED(o), end - pos, t); s->piece[s->n++] = (o / 4) << 12 | (end - pos); pos = end;
		}
	}
	s->magic = STAGE_MAGIC; s->len = size; s->file = c; s->crc = crc_(~0u, (u8 *)&s->n, 16 + s->n * 4, t); return 0;
}
/* The file as the boot stage will see it, or as an open file: is the sum in its head right? What is staged is looked at once more,
 * because that is what gets installed, whatever happened to the file or its place in flash since. */
static long some(int fd, const struct stage *s, u32 at, char *d, u32 n)	/* the next bytes */
{
	u32 i, l; if (!s) return sys(NR_read, fd, d, n);
	for (i = 0; i < s->n && at >= (l = s->piece[i] & 4095); i++) at -= l;
	if (i == s->n) return 0; l -= at; if (l > n) l = n; memcpy(d, FLASHED((s->piece[i] >> 12) * 4) + at, l); return l;
}
/* A signed one ends with "PICOSIG1" and 64 bytes: an Ed25519 signature for the first 40 bytes of the head and the SHA-256 of
 * what lies between head and this tail. The sum in the head covers the tail, too. */
#define TAIL 72
static void final(const u32 *was, const u8 *part, u32 len, u8 *out)	/* the sum, when no more than len bytes would come */
{
	u32 h[8], n = len & 63, i; u8 b[64]; memcpy(h, was, 32); memcpy(b, part, n); b[n++] = 0x80; if (n > 56) { memset(b + n, 0, 64 - n); sha256(h, b); n = 0; }
	memset(b + n, 0, 64 - n); for (i = 0; i < 4; i++) b[63 - i] = len << 3 >> 8 * i; b[59] = len >> 29; sha256(h, b); for (i = 0; i < 32; i++) out[i] = h[i / 4] >> (24 - i % 4 * 8);
}
static int whole_(int fd, const struct stage *s, u32 size, const u8 *key)	/* 0: damaged, 1: whole, 2: and signed with this key */
{
	struct head g; u32 h[8], at, i, len = 0, cut = size - sizeof g - TAIL; u8 b[64], sum[32], msg[72], tail[TAIL]; long r;
	for (at = 0; at < sizeof g; at += r) if ((r = some(fd, s, at, (char *)&g + at, sizeof g - at)) <= 0) return 0;
	if (size < sizeof g + TAIL) return 0; memcpy(h, shak + 64, 32);
	for (; (r = some(fd, s, at, L1, 512)) > 0; at += r) for (i = 0; i < (u32)r; i++) {
		if (len == cut) memcpy(msg, &g, 40), final(h, b, len, msg + 40);
		if (len >= cut && len - cut < TAIL) tail[len - cut] = L1[i];
		b[len++ & 63] = L1[i]; if (!(len & 63)) sha256(h, b);
	}
	final(h, b, len, sum); if (len != size - sizeof g || memcmp(sum, g.sha, 32)) return 0;
	return key && !memcmp(tail, "PICOSIG1", 8) && !crypto_ed25519_check(tail + 8, key, msg, 72) ? 2 : 1;
}
static u32 seal(u32 *len) { const u32 *p = (const u32 *)FLASHED(SEAL); *len = p[1]; return p[0] == 0x4f434950 && p[1] <= 0x200000 ? p[2] : 0; }	/* what this system says of itself (tools/mkimage.py); 0: nothing */
static int for_this(u32 want)	/* is the system in flash, byte for byte, the one that a small update is for? */
{
	u32 t[16], i, c, len, m; const u8 *f = FLASHED(0); static const u8 none[16] = { 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 }; if (!want || seal(&len) != want || len <= SEAL + 16) return 0;
	for (i = 0; i < 16; i++) { for (c = i, m = 0; m < 4; m++) c = c >> 1 ^ (c & 1 ? 0xedb88320 : 0); t[i] = c; }
	c = crc_(~0u, f, SEAL, t); c = crc_(c, none, 16, t); return ~crc_(c, f + SEAL + 16, len - SEAL - 16, t) == want;
}
static int said(const char *f, const char *why) { flush(); ofd = 2; pf("update: %s: %s\n", f, why); flush(); ofd = 1; return 1; }
static int __attribute__((noinline)) take(const char *f, u32 f_, int listed)	/* listed: its sum was in the signed list already */
{
	u32 only = f_ & 1, size, got; struct head *h; struct stat64 st; char req[24] = "stage "; struct node *n; int fd, i, r, keyed; u8 *b, k[32]; const u8 *key; long x;
	x = sys(NR_mmap2, 0, sizeof(struct stage), 3, 0x22, -1, 0); if (BADPTR(x)) return fail(f, x); b = (u8 *)x; x = sys(NR_mmap2, 0, MOST * sizeof(struct node), 3, 0x22, -1, 0); if (BADPTR(x)) return fail(f, x); n = (struct node *)x;
	h = (struct head *)b;
	if (f[0] == '-' && !f[1]) {
		if ((fd = sys(NR_open, UP, 01101, 0600)) < 0) return fail(UP, fd);
		do { for (got = 0; got < 4096 && (x = sys(NR_read, 0, b + got, 4096 - got)) > 0; got += x) ; if (got && (x = sys(NR_write, fd, b, got)) != (long)got) { sys(NR_close, fd); sys(NR_unlink, UP); if (x >= 0 || x == -28) { flush(); ofd = 2; ps("update: there is not enough room on /data: a new version needs about 1400 KB for a while (df /data).\nNothing was changed. `pkg list` shows what could be removed, `du -a /data | sort -rn | head` what is large.\n"); flush(); ofd = 1; return 1; } return fail(UP, x); } } while (got == 4096);
		sys(NR_close, fd); f = UP;
	}
	else if (strstr(f, "://")) { if (call("wget", "-O", UP, f, NULL)) { sys(NR_unlink, UP); return said(f, "could not be fetched"); } f = UP; }
	if ((fd = sys(NR_open, f, 0, 0)) < 0) return fail(f, fd);
	sys(NR_stat64, f, &st); size = st.size; x = sys(NR_read, fd, h, sizeof *h);
	if (x != sizeof *h || (memcmp(h->magic, "PICOUP01", 8) && memcmp(h->magic, "PICODL01", 8)) || h->version[15]) { sys(NR_close, fd); r = said(f, "this is no new version of PicoLinux; the file is called picolinux.up"); goto out; }
	sys(NR_lseek, fd, 0, 0); keyed = !listed && setting("key", URL, 200); key = keyed && !unhex(k, URL, 32) ? k : NULL; i = whole_(fd, NULL, size, key); sys(NR_close, fd); r = !i; if (r) { said(f, "damaged on the way; nothing was changed"); goto out; }
	if (h->magic[4] == 'D' && !for_this(h->zero)) { r = said(f, "this small update is for another version than the one that is here; take the whole one, picolinux.up"); goto out; }
	pf("this is %s, the file has %s, %s\n", VERSION, h->version, listed ? "and it is the one in the signed list" : i == 2 ? "signed with the key in /etc/pkg.conf" : keyed ? "not signed with the key in /etc/pkg.conf" : "and there is no key in /etc/pkg.conf to check who made it"); flush(); if (only) goto out;
	if (keyed && i != 2 && !(f_ & 2)) { r = said(f, "nothing was changed; -f installs it in spite of that"); goto out; }
	sys(NR_sync);
	pico("mailbox", NULL, 0);	/* lets this program see the flash of /data */
	if (stage((u32)st.ino, size, (struct stage *)b, n)) { r = said(f, "it must be a file in /data, in one piece; try: update - < FILE"); goto out; }
	if (whole_(-1, (struct stage *)b, size, key) != i) { r = said(f, "its pieces in the flash are not right; nothing was changed"); goto out; }
	for (i = 0; i < 8; i++) req[6 + i] = "0123456789abcdef"[(u32)b >> (28 - 4 * i) & 15]; req[14] = 0; if ((x = pico(req, NULL, 0)) < 0) { r = fail("update", x); goto out; }
	ps("restarting with the new version; this takes about a minute. Do not cut the power.\n"); flush(); sys(NR_sync);
	return fail("reboot", sys(NR_reboot, 0xfee1dead, 672274793, 0x01234567, NULL));
out:	if (!strcmp(f, UP)) sys(NR_unlink, UP);
	return r;
}
int update_main(int c, char **v)
{
	u32 f_ = opts(&c, &v, "nfy", NULL); if (c > 1) return usage();
	if (sys(201)) return bad("only root may do this");
	return c ? take(v[0], f_, 0) : online(f_);
}
