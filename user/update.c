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
		for (k = 0, o = 0x200000; o < 0x400000; ) {
			const u8 *p = FLASHED(o); u32 w = *(const u32 *)p, len;
			if ((w & 0xffff) != 0x1985 || (len = le(p + 4)) < 12 || len > 0x10000 || crc_(0, p, 8, t) != le(p + 8)) { o += 4; continue; }
			if (w >> 16 == 0xe002 && le(p + 12) == ino && le(p + 52) && le(p + 44) - base < WINDOW) {	/* valid, of this file, not empty */
				if (p[56] || le(p + 48) != le(p + 52) || k == MOST) return 1;	/* packed by JFFS2: not with our settings */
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
static int said(const char *f, const char *why) { flush(); ofd = 2; pf("update: %s: %s\n", f, why); flush(); ofd = 1; return 1; }
int update_main(int c, char **v)
{
	u32 only = opts(&c, &v, "n", NULL), size, got; const char *f; struct head *h; struct stat64 st; char sum[65], req[24] = "stage "; struct node *n; int fd, i, r; u8 *b; long x;
	if (c != 1) return usage(); f = v[0];
	if (sys(201)) return bad("only root may do this");
	x = sys(NR_mmap2, 0, sizeof(struct stage), 3, 0x22, -1, 0); if (BADPTR(x)) return fail(f, x); b = (u8 *)x; x = sys(NR_mmap2, 0, MOST * sizeof(struct node), 3, 0x22, -1, 0); if (BADPTR(x)) return fail(f, x); n = (struct node *)x;
	h = (struct head *)b;
	if (f[0] == '-' && !f[1]) {
		if ((fd = sys(NR_open, UP, 01101, 0600)) < 0) return fail(UP, fd);
		do { for (got = 0; got < 4096 && (x = sys(NR_read, 0, b + got, 4096 - got)) > 0; got += x) ; if (got && (x = sys(NR_write, fd, b, got)) != (long)got) { sys(NR_close, fd); sys(NR_unlink, UP); return fail(UP, x < 0 ? x : 28); } } while (got == 4096);
		sys(NR_close, fd); f = UP;
	}
	else if (strstr(f, "://")) { if (call("wget", "-O", UP, f, NULL)) { sys(NR_unlink, UP); return said(f, "could not be fetched"); } f = UP; }
	if ((fd = sys(NR_open, f, 0, 0)) < 0) return fail(f, fd);
	sys(NR_stat64, f, &st); size = st.size; x = sys(NR_read, fd, h, sizeof *h);
	if (x != sizeof *h || memcmp(h->magic, "PICOUP01", 8) || h->version[15]) { sys(NR_close, fd); r = said(f, "this is no new version of PicoLinux; the file is called picolinux.up"); goto out; }
	for (i = 0; i < 32; i++) sum[2 * i] = "0123456789abcdef"[h->sha[i] >> 4], sum[2 * i + 1] = "0123456789abcdef"[h->sha[i] & 15]; sum[64] = 0;
	r = !hashed_from(fd, sum); if (r) { said(f, "damaged on the way; nothing was changed"); goto out; }
	pf("this is %s, the file has %s\n", VERSION, h->version); flush(); if (only) goto out;
	sys(NR_sync);
	pico("mailbox", NULL, 0);	/* lets this program see the flash of /data */
	if (stage((u32)st.ino, size, (struct stage *)b, n)) { r = said(f, "it must be a file in /data, in one piece; try: update - < FILE"); goto out; }
	for (i = 0; i < 8; i++) req[6 + i] = "0123456789abcdef"[(u32)b >> (28 - 4 * i) & 15]; req[14] = 0; if ((x = pico(req, NULL, 0)) < 0) { r = fail("update", x); goto out; }
	ps("restarting with the new version; this takes about a minute. Do not cut the power.\n"); flush(); sys(NR_sync);
	return fail("reboot", sys(NR_reboot, 0xfee1dead, 672274793, 0x01234567, NULL));
out:	if (!strcmp(f, UP)) sys(NR_unlink, UP);
	return r;
}
