/* gzip, gunzip, zcat, tar, diff. */
#include "pico.h"
static char *more(u32 n) { long r = sys(NR_mmap2, 0, n, 3, 0x22, -1, 0); return BADPTR(r) ? NULL : (char *)r; }
/* ---- unpacking ---- */
struct z {
	int in, out; u32 got, at, bits, nbits, crc, w; u8 eof, bad; u8 ib[1024];
	u8 *win; u16 lcnt[16], lsym[288], dcnt[16], dsym[32]; int (*sink)(struct z *, const u8 *, u32); void *who;
};
/* two pieces: the kernel finds 32 KB in one more easily than 64 */
static struct z *zopen(void) { struct z *z = (struct z *)more(sizeof *z); if (z && !(z->win = (u8 *)more(32768))) sys(NR_munmap, z, sizeof *z), z = NULL; return z; }
static void zclose(struct z *z) { sys(NR_munmap, z->win, 32768); sys(NR_munmap, z, sizeof *z); }
static u32 crc(u32 c, const u8 *p, u32 n)
{
	static const u32 t[16] = { 0, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
	for (c = ~c; n--; ) { c ^= *p++; c = c >> 4 ^ t[c & 15]; c = c >> 4 ^ t[c & 15]; }
	return ~c;
}
static int byte(struct z *z)
{
	if (z->at == z->got) { long r = z->eof ? 0 : sys(NR_read, z->in, z->ib, sizeof z->ib); if (r <= 0) { z->eof = 1; return -1; } z->got = r; z->at = 0; }
	return z->ib[z->at++];
}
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
	for (l = 1; l < 16 && !z->bad; l++) { code |= take(z, 1); if (code - cnt[l] < first) return sym[i + code - first]; i += cnt[l]; first = (first + cnt[l]) << 1; code <<= 1; }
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
static int tofd(struct z *z, const u8 *p, u32 n) { while (n) { long r = sys(NR_write, z->out, p, n); if (r <= 0) { fail("write", r ? r : 28); return 1; } p += r; n -= r; } return 0; }
/* ---- packing: matches through a small hash table, and the fixed codes, which need no second look ---- */
struct d { int out; u32 bits, nbits, crc, size, n, on; u8 ob[2048]; u16 head[2048]; u8 b[16384]; };
static void whole(int fd, const void *b, u32 n) { const char *p = b; while (n) { long r = sys(NR_write, fd, p, n); if (r <= 0) { fail("write", r ? r : 28); sys(NR_exit, 1); } p += r; n -= r; } }
static void db(struct d *d, u32 v, u32 n) { d->bits |= v << d->nbits; d->nbits += n; while (d->nbits >= 8) { d->ob[d->on++] = d->bits; d->bits >>= 8; d->nbits -= 8; if (d->on == sizeof d->ob) whole(d->out, d->ob, d->on), d->on = 0; } }
static u32 turned(u32 v, u32 n) { u32 r = 0; while (n--) r = r << 1 | (v & 1), v >>= 1; return r; }
static void lit(struct d *d, u32 c) { if (c < 144) db(d, turned(48 + c, 8), 8); else if (c < 256) db(d, turned(400 + c - 144, 9), 9); else if (c < 280) db(d, turned(c - 256, 7), 7); else db(d, turned(192 + c - 280, 8), 8); }
static u32 hash(const u8 *p) { return ((p[0] << 16 | p[1] << 8 | p[2]) * 0x9e3779b1u) >> 21; }
static void squeeze(struct d *d, u32 i, u32 to)	/* packs b[i..to); matches may begin anywhere before */
{
	while (i < to) {
		u32 best = 0, at = 0, j, s, k;
		if (i + 3 <= to) { u16 *h = &d->head[hash(d->b + i)]; j = *h; if (j && j <= i) { for (j--, k = 0; k < 258 && i + k < to && d->b[j + k] == d->b[i + k]; k++) ; if (k >= 3) best = k, at = i - j; } *h = i + 1; }
		if (!best) { lit(d, d->b[i++]); continue; }
		for (s = 28; lbase[s] > best; s--) ;
		lit(d, 257 + s); db(d, best - lbase[s], lext[s]);
		for (s = 29; dbase[s] > at; s--) ;
		db(d, turned(s, 5), 5); db(d, at - dbase[s], dext[s]);
		for (k = 1; k < best; k++) if (i + k + 3 <= to) d->head[hash(d->b + i + k)] = i + k + 1;
		i += best;
	}
}
static void begin(struct d *d) { static const u8 h[10] = { 0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3 }; u32 i; for (i = 0; i < 10; i++) db(d, h[i], 8); db(d, 1, 1); db(d, 1, 2); }
static void pack(struct d *d, const u8 *p, u32 n)
{
	d->crc = crc(d->crc, p, n); d->size += n;
	while (n) {
		u32 k = sizeof d->b - d->n; if (k > n) k = n;
		memcpy(d->b + d->n, p, k); squeeze(d, d->n, d->n + k); d->n += k; p += k; n -= k;
		if (d->n == sizeof d->b) { u32 i, half = sizeof d->b / 2; memcpy(d->b, d->b + half, half); d->n = half; for (i = 0; i < 2048; i++) d->head[i] = d->head[i] > half ? d->head[i] - half : 0; }
	}
}
static void finish(struct d *d) { int i; lit(d, 256); if (d->nbits & 7) db(d, 0, 8 - (d->nbits & 7)); for (i = 0; i < 4; i++) db(d, d->crc >> 8 * i & 255, 8); for (i = 0; i < 4; i++) db(d, d->size >> 8 * i & 255, 8); whole(d->out, d->ob, d->on); d->on = 0; }
static int complain(const char *n, const char *m) { flush(); ofd = 2; pf("%s: %s: %s\n", me, n, m); flush(); ofd = 1; return 1; }
static int gzfile(const char *n, int in, int out, int un)
{
	int r = 0;
	if (un) {
		struct z *z = zopen(); int any = 0; if (!z) return fail(n, 12);
		z->in = in; z->out = out; z->sink = tofd;
		for (;;) {	/* several packed files in a row are one */
			int a = byte(z); if (a < 0 && any) break;
			if (a != 0x1f || byte(z) != 0x8b) { if (!any) r = complain(n, "not in gzip format"); break; }
			any = 1; if (inflate(z)) { r = complain(n, "the packed data is damaged"); break; }
		}
		zclose(z); return r;
	}
	{ struct d *d = (struct d *)more(sizeof *d); u8 *b = (u8 *)more(4096); long k; if (!d || !b) return fail(n, 12); d->out = out; begin(d); while ((k = sys(NR_read, in, b, 4096)) > 0) pack(d, b, k); finish(d); sys(NR_munmap, d, sizeof *d); sys(NR_munmap, b, 4096); return k < 0 ? fail(n, k) : 0; }
}
int gzip_main(int c, char **v)
{
	u32 f = opts(&c, &v, "dckfv123456789", NULL); int un = f & 1 || me[1] == 'u' || me[0] == 'z', i, r = 0, con = f & 2 || me[0] == 'z'; char o[120];
	if (!c) { if (!un && term(1, NULL)) return bad("packed data is not for a terminal"); return gzfile("standard input", 0, 1, un); }
	for (i = 0; i < c; i++) {
		int in, out = 1; u32 l = strlen(v[i]); struct stat64 a, b;
		if ((in = sys(NR_open, v[i], 0, 0)) < 0) { r = fail(v[i], in); continue; }
		sys(197, in, &a);
		if (l > 110 || ISDIR(a.mode)) { r = fail(v[i], l > 110 ? 36 : 21); sys(NR_close, in); continue; }
		if (!con) {
			int e = 0; memcpy(o, v[i], l + 1);
			if (!un) memcpy(o + l, ".gz", 4); else if (l > 4 && !strcmp(o + l - 4, ".tgz")) memcpy(o + l - 3, "tar", 4); else if (l > 3 && !strcmp(o + l - 3, ".gz")) o[l - 3] = 0; else e = complain(o, "the name does not end in .gz");
			if (!e && !(f & 8) && sys(NR_stat64, o, &b) >= 0) e = fail(o, 17);
			if (!e && (out = sys(NR_open, o, 01101, a.mode & 0777)) < 0) e = fail(o, out);
			if (e) { r = 1; sys(NR_close, in); continue; }
		}
		if (gzfile(v[i], in, out, un)) { r = 1; if (!con) sys(NR_unlink, o); }
		else if (!con) { if (f & 16) { sys(NR_stat64, o, &b); pf("%s: %u -> %u\n", v[i], (u32)a.size, (u32)b.size); } if (!(f & 4)) sys(NR_unlink, v[i]); }
		sys(NR_close, in); if (out != 1) sys(NR_close, out);
	}
	return r;
}
/* ---- tar ---- */
#define MARK "picolinux-backup"	/* the first file of a backup */
struct tar { int fd, out, kind, err; struct d *d; u32 left, fill, pad, mode, mtime; char **only; int nonly; u8 list, verbose, print, hit, keep; u32 uid, gid, self, count, bytes; u8 b[512]; char name[256]; };	/* keep: 1 a restore whose first file is still to come, 2 behind it, 3 one that does not stop at an error */
static void tput(struct tar *t, const void *p, u32 n) { if (t->d) pack(t->d, p, n); else whole(t->fd, p, n); }
static void octal(u8 *p, int n, u32 v) { p[--n] = 0; while (n) p[--n] = '0' + (v & 7), v >>= 3; }
static u32 octals(const u8 *p, int n) { u32 v = 0; for (; n--; p++) if (*p >= '0' && *p <= '7') v = v * 8 + *p - '0'; return v; }
static void put(struct tar *t) { u8 *b = t->b; u32 s = 0, i; memset(b + 148, ' ', 8); for (i = 0; i < 512; i++) s += b[i]; octal(b + 148, 7, s); tput(t, b, 512); }
static int tadd(struct tar *t, char *path, u32 room)
{
	struct stat64 s; u32 l, k; int fd = -1, dir, e = 0; const char *n = path; long r; u8 *b = t->b;
	if ((r = sys(NR_lstat64, path, &s)) < 0) return fail(path, r);
	dir = ISDIR(s.mode); while (*n == '/') n++;
	if ((!ISREG(s.mode) && !dir && !ISLNK(s.mode)) || (t->self && s.ino_ == t->self)) return 0;
	t->count++;
	if ((l = strlen(n)) > 250) return fail(path, 36);
	while (l && n[l - 1] == '/') l--;
	if (ISREG(s.mode) && (fd = sys(NR_open, path, 0, 0)) < 0) return fail(path, fd);
	if (t->verbose) { flush(); ofd = t->fd == 1 ? 2 : 1; pf("%s%s\n", path, dir ? "/" : ""); flush(); ofd = 1; }
	memset(b, 0, 512);
	if (l + dir > 99) {	/* a long name goes ahead as a piece of data */
		memcpy(b, "././@LongLink", 13); octal(b + 100, 8, 0644); octal(b + 124, 12, l + dir + 1); octal(b + 136, 12, 0); b[156] = 'L'; memcpy(b + 257, "ustar  ", 8); put(t);
		memset(b, 0, 512); memcpy(b, n, l); if (dir) b[l] = '/'; tput(t, b, 512); memset(b, 0, 512);
	}
	memcpy(b, n, l > 99 ? 99 : l); if (dir && l < 99) b[l] = '/';
	octal(b + 100, 8, s.mode & 07777); octal(b + 108, 8, s.uid); octal(b + 116, 8, s.gid); octal(b + 124, 12, fd >= 0 ? s.size : 0); octal(b + 136, 12, s.mt);
	b[156] = dir ? '5' : fd < 0 ? '2' : '0'; memcpy(b + 257, "ustar", 6); memcpy(b + 263, "00root", 6); memcpy(b + 297, "root", 4); if (!dir && fd < 0) sys(NR_readlink, path, b + 157, 99);
	put(t);
	if (fd >= 0) {	/* exactly as many bytes as announced, even if the file grows or shrinks now */
		u32 left = s.size; while (left) { u32 want = left < 512 ? left : 512, got = 0; memset(b, 0, 512); while (got < want && (r = sys(NR_read, fd, b + got, want - got)) > 0) got += r; tput(t, b, 512); left -= want; }
		sys(NR_close, fd);
	}
	if (!dir) return 0;
	{ char f[NAMELEN]; k = strlen(path); while (k > 1 && path[k - 1] == '/') k--; f[0] = 0;
	  while (nextname(path, ALL, f, f) > 0) { u32 m = strlen(f); if (k + m + 2 > room) { e = fail(path, 36); break; } path[k] = '/'; memcpy(path + k + 1, f, m + 1); e |= tadd(t, path, room); path[k] = 0; } }
	return e;
}
static int parents(char *n)	/* makes the folders above; a link among them could lead anywhere, and an archive can bring its own */
{ char *p; struct stat64 st; int link = 0; for (p = n + 1; *p && !link; p++) if (*p == '/') { *p = 0; if (sys(NR_mkdir, n, 0755) < 0) link = sys(NR_lstat64, n, &st) >= 0 && ISLNK(st.mode); *p = '/'; } return link; }
static void owned(struct tar *t) { sys(198, t->name, t->uid, t->gid); if (t->kind != '2') sys(NR_chmod, t->name, t->mode); }
static void closing(struct tar *t) { if (t->out > 2) { struct ts w[2] = { { t->mtime, 0 }, { t->mtime, 0 } }; sys(NR_close, t->out); if (t->keep) owned(t); sys(NR_utimensat, -100, t->name, w, 0); } t->out = -1; if (t->kind != 'L') t->name[0] = 0; }
static void member(struct tar *t)	/* a complete header is in b */
{
	u8 *b = t->b; char *nm = t->name, *q; u32 i; int k, yes = !t->nonly, up = 0;
	if (!nm[0]) { u32 x = 0; if (!memcmp(b + 257, "ustar\0", 6) && b[345]) { for (; x < 155 && b[345 + x]; x++) nm[x] = b[345 + x]; nm[x++] = '/'; } for (i = 0; i < 100 && b[i] && x < 255; i++) nm[x++] = b[i]; nm[x] = 0; }
	while (*nm == '/') memmove(nm, nm + 1, strlen(nm));
	for (q = nm; *q; ) { if (q[0] == '.' && q[1] == '.' && (!q[2] || q[2] == '/')) up = 1; while (*q && *q != '/') q++; while (*q == '/') q++; }
	for (k = 0; k < t->nonly; k++) { u32 l = strlen(t->only[k]); while (l && t->only[k][l - 1] == '/') l--; if (!strncmp(nm, t->only[k], l) && (!nm[l] || nm[l] == '/')) yes = 1; }
	if (!yes) return;
	if (t->keep) {
		if (t->keep == 1) { if (strcmp(nm, MARK)) { t->err = bad("this is no backup of PicoLinux"); return; } t->keep = t->print ? 3 : 2; t->print = 0; if (t->kind == '0' && t->left < 200) t->out = 2; return; }	/* where it comes from: for the screen */
		if (strncmp(nm, "data/", 5) || !nm[5]) return; if (t->keep == 2) memmove(nm, nm + 5, strlen(nm + 5) + 1);
		t->count++; t->bytes += t->left; if (t->list) return;
	}
	t->hit = 1; b[256] = 0;
	if (up && !t->list) { t->err = bad("a name with .. was left out"); return; }
	if (t->list || t->verbose) {
		flush(); ofd = t->print ? 2 : 1;
		if (t->list && t->verbose) { struct when w; char z[80]; when(t->mtime, tzrule(z), &w); pc(t->kind == '5' ? 'd' : t->kind == '2' ? 'l' : '-'); for (k = 8; k >= 0; k--) pc(t->mode >> k & 1 ? "xwr"[k % 3] : '-'); pf(" %8u ", t->left); stamp("%Y-%m-%d %H:%M ", t->mtime, &w); }
		ps(nm); if (t->list && t->verbose && t->kind == '2') ps(" -> "), ps((char *)b + 157);
		pc('\n'); flush(); ofd = 1;
	}
	if (t->list) return;
	if (t->print) { if (t->left && t->kind == '0') t->out = 1; return; }
	if (parents(nm)) { t->err = bad("a name that goes through a link was left out"); return; } k = 0;
	if (t->kind == '5') { for (i = strlen(nm); i && nm[i - 1] == '/'; ) nm[--i] = 0; if (i) sys(NR_mkdir, nm, t->mode); if (t->keep) owned(t); return; }
	if (t->kind != '0' && t->kind != '7' && t->kind != '1' && t->kind != '2') return;
	sys(NR_unlink, nm);
	if (t->kind == '1') k = sys(NR_link, b + 157, nm); else if (t->kind == '2') k = sys(NR_symlink, b + 157, nm); else if ((k = sys(NR_open, nm, 01101, t->mode & 0777)) >= 0) { t->out = k; if (!t->left) closing(t); }
	if (k < 0) t->err = fail(nm, k); else if (t->keep && t->kind == '2') sys(198, nm, t->uid, t->gid);
}
static int tfeed(struct tar *t, const u8 *p, u32 n)	/* the archive, in pieces of any size; 1 when it is none */
{
	while (n) {
		u32 k, s, i; u8 *b = t->b; if (t->keep && t->keep < 3 && t->err) return 1;
		if (t->left) {
			k = t->left < n ? t->left : n;
			if (t->kind == 'L') { for (i = 0; i < k && t->fill < 255; i++) t->name[t->fill++] = p[i]; t->name[t->fill] = 0; }
			else if (t->out >= 0) { long r = sys(NR_write, t->out, p, k); if (r != (long)k) { t->err = fail(t->name, r < 0 ? r : 28); closing(t); } }
			p += k; n -= k; if (!(t->left -= k)) t->fill = 0, closing(t);
			continue;
		}
		if (t->pad) { k = t->pad < n ? t->pad : n; p += k; n -= k; t->pad -= k; continue; }
		k = 512 - t->fill; if (k > n) k = n; memcpy(b + t->fill, p, k); t->fill += k; p += k; n -= k; if (t->fill < 512) return 0;
		t->fill = 0; for (s = i = 0; i < 512; i++) s += i >= 148 && i < 156 ? ' ' : b[i];
		if (s == 256) continue;		/* only zeros: the end */
		if (octals(b + 148, 8) != s) { t->err = bad("this is not a tar archive, or it is damaged"); return 1; }
		t->left = octals(b + 124, 12); t->mtime = octals(b + 136, 12); t->mode = octals(b + 100, 8) & 07777; t->uid = octals(b + 108, 8); t->gid = octals(b + 116, 8); t->kind = b[156] ? b[156] : '0'; t->pad = -t->left & 511; t->out = -1;
		if (t->kind == 'L') t->name[0] = 0; else if (t->kind != 'x' && t->kind != 'g') { member(t); if (!t->left) t->name[0] = 0; }
	}
	return 0;
}
static int zfeed(struct z *z, const u8 *p, u32 n) { return tfeed(z->who, p, n); }
int tar_main(int c, char **v)
{
	const char *file = NULL, *dir = NULL, *p; int mode = 0, z = 0, i, r = 0, a, b; struct tar *t; struct z *q;
	if (c < 2) return usage();
	if (!(t = (struct tar *)more(sizeof *t))) return fail("tar", 12);
	for (i = 1; i < c && (i == 1 || v[i][0] == '-'); i++)
		for (p = v[i] + (v[i][0] == '-'); *p; p++) {
			if (*p == 'f' || *p == 'C') { const char *w = p[1] ? p + 1 : i + 1 < c ? v[++i] : NULL; if (!w) return usage(); if (*p == 'f') file = w; else dir = w; break; }
			if (strchr("cxt", *p)) mode = *p; else if (*p == 'z') z = 1; else if (*p == 'v') t->verbose = 1; else if (*p == 'O') t->print = 1; else if (!strchr("ph", *p)) return usage();
		}
	if (!mode) return usage();
	if (file && !strcmp(file, "-")) file = NULL;
	if (mode == 'c') {
		char *path = more(4096); if (!path) return fail("tar", 12);
		if (i == c) return bad("there is nothing to pack");
		if (!file && term(1, NULL)) return bad("an archive is not for a terminal");
		t->fd = 1; if (file && (t->fd = sys(NR_open, file, 01101, 0644)) < 0) return fail(file, t->fd);
		if (dir && (r = sys(NR_chdir, dir)) < 0) return fail(dir, r);
		if (z) { if (!(t->d = (struct d *)more(sizeof *t->d))) return fail("tar", 12); t->d->out = t->fd; begin(t->d); }
		for (r = 0; i < c; i++) if (strlen(v[i]) < 1000) { memcpy(path, v[i], strlen(v[i]) + 1); r |= tadd(t, path, 1024); }
		memset(t->b, 0, 512); tput(t, t->b, 512); tput(t, t->b, 512); if (t->d) finish(t->d);
		return r;
	}
	if (!(q = zopen())) return fail("tar", 12);
	if (file && (q->in = sys(NR_open, file, 0, 0)) < 0) return fail(file, q->in);
	if (dir && (r = sys(NR_chdir, dir)) < 0) return fail(dir, r);
	t->list = mode == 't'; t->only = v + i; t->nonly = c - i; t->out = -1; q->sink = zfeed; q->who = t; r = 0;
	a = byte(q); b = byte(q);
	if (a == 0x1f && b == 0x8b) { if (inflate(q) && !t->err) r = bad("the packed data is damaged"); }
	else if (a >= 0) { u8 two[2] = { a, b }; int end = tfeed(t, two, 2); while (!end && (q->at < q->got || byte(q) >= 0)) { if (q->at == 1) q->at = 0; end = tfeed(t, q->ib + q->at, q->got - q->at); q->at = q->got; } }
	if (!r && !t->err) { if (t->left || t->fill) r = bad("the archive ends too early"); else if (t->nonly && !t->hit) r = bad("not in the archive"); }
	return r | t->err;
}
/* ---- diff ---- */
static u32 count(const char *b, u32 n) { u32 k = 0, i; for (i = 0; i < n; i++) k += b[i] == '\n'; return k + (n && b[n - 1] != '\n'); }
static void number(char *b, u32 n, u32 *h, char **at, int w)	/* a number for each line, and where it begins */
{ u32 k = 0, i = 0; while (i < n) { u32 x = 5381; at[k] = b + i; for (; i < n && b[i] != '\n'; i++) if (!w || (b[i] != ' ' && b[i] != '\t')) x = x * 33 ^ (u8)b[i]; if (i == n) x ^= 0x5bd1e995; h[k++] = x; i++; } at[k] = b + n + (n && b[n - 1] != '\n'); }
static void show(char m, char **at, u32 k, const char *end) { char *p = at[k], *e = at[k + 1] - 1; pc(m); if (m == '<' || m == '>') pc(' '); while (p < e) pc(*p++); pc('\n'); if (e == end) ps("\\ No newline at end of file\n"); }
static void range(u32 a, u32 b) { if (b == a) pf("%u", a); else if (b - a == 1) pf("%u", b); else pf("%u,%u", a + 1, b); }
/* The shortest way from one file to the other (Myers). Each step keeps its row; files that differ in more than
 * MOST lines count as different from the first to the last difference. */
#define MOST 180
#define ROW(z) ((z) < -(d - 1) || (z) > d - 1 ? -1 : (int)row[((z) + d - 1) / 2])
static int compare(u32 *a, u32 *b, int N, int M, u8 *ca, u8 *cb)
{
	int D = N + M > MOST ? MOST : N + M, off = D + 1, d, k, done = 0, X, Y; u32 room = (D + 1) * (D + 2) + 4; u16 *trail = (u16 *)more(room + 4 * (2 * D + 4)); int *f = (int *)((char *)trail + (room & ~3u));
	if (!trail) return 1;
	for (d = 0; d <= D && !done; d++) {
		u16 *row = trail + d * (d + 1) / 2;
		for (k = -d; k <= d; k += 2) {
			X = k == -d || (k != d && f[off + k - 1] < f[off + k + 1]) ? f[off + k + 1] : f[off + k - 1] + 1;
			for (Y = X - k; X < N && Y < M && Y >= 0 && a[X] == b[Y]; X++, Y++) ;
			f[off + k] = X; row[(k + d) / 2] = X;
			if (X >= N && Y >= M) { done = 1; break; }
		}
		if (done) break;
	}
	if (!done) { memset(ca, 1, N); memset(cb, 1, M); return 0; }
	for (X = N, Y = M; d > 0; d--) {
		u16 *row = trail + (d - 1) * d / 2; int kk = X - Y, down = kk == -d || (kk != d && ROW(kk - 1) < ROW(kk + 1)), pk = down ? kk + 1 : kk - 1;
		X = ROW(pk); Y = X - pk; if (down) cb[Y] = 1; else ca[X] = 1;
	}
	return 0;
}
int diff_main(int c, char **v)
{
	u32 f, n[2], len[2], *h[2], i, j, pre = 0, A, B, x, y; int fd; char *b[2], **at[2]; u8 *chg[2]; struct stat64 s;
	f = opts(&c, &v, "uqwb", NULL); if (c != 2) return usage() + 1;
	for (i = 0; i < 2; i++) {
		fd = !strcmp(v[i], "-") ? 0 : (int)sys(NR_open, v[i], 0, 0); if (fd < 0) return fail(v[i], fd) + 1;
		if (sys(197, fd, &s) >= 0 && ISDIR(s.mode)) return fail(v[i], 21) + 1;
		if (!(b[i] = readall(fd, &len[i], NULL))) return fail(v[i], 12) + 1;
		n[i] = count(b[i], len[i]);
	}
	if (len[0] == len[1] && !memcmp(b[0], b[1], len[0])) return 0;
	if (f & 2) { pf("Files %s and %s differ\n", v[0], v[1]); return 1; }
	for (i = 0; i < 2; i++) { if (!(h[i] = (u32 *)more(n[i] * 9 + 16))) return fail(me, 12) + 1; at[i] = (char **)(h[i] + n[i]); chg[i] = (u8 *)(at[i] + n[i] + 1); number(b[i], len[i], h[i], at[i], f & 12); }
	while (pre < n[0] && pre < n[1] && h[0][pre] == h[1][pre]) pre++;
	for (A = n[0], B = n[1]; A > pre && B > pre && h[0][A - 1] == h[1][B - 1]; A--, B--) ;
	if (A == pre && B == pre) return 0;
	if (compare(h[0] + pre, h[1] + pre, A - pre, B - pre, chg[0] + pre, chg[1] + pre)) return fail(me, 12) + 1;
	if (f & 1) pf("--- %s\n+++ %s\n", v[0], v[1]);
	for (x = y = 0; x < n[0] || y < n[1]; ) {
		u32 a0 = x, b0 = y; const char *e0 = b[0] + len[0], *e1 = b[1] + len[1];
		if (x < n[0] && y < n[1] && !chg[0][x] && !chg[1][y]) { x++; y++; continue; }
		if (!(f & 1)) {
			while (x < n[0] && chg[0][x]) x++;
			while (y < n[1] && chg[1][y]) y++;
			if (a0 == x && b0 == y) break;
			range(a0, x); pc(a0 == x ? 'a' : b0 == y ? 'd' : 'c'); range(b0, y); pc('\n');
			for (i = a0; i < x; i++) show('<', at[0], i, e0);
			if (x > a0 && y > b0) ps("---\n");
			for (i = b0; i < y; i++) show('>', at[1], i, e1);
			continue;
		}
		{ u32 near = x < 3 ? x : 3, same = 0; a0 -= near; b0 -= near;
		  for (i = x, j = y; (i < n[0] || j < n[1]) && same < 7; ) { if (i < n[0] && chg[0][i]) i++, same = 0; else if (j < n[1] && chg[1][j]) j++, same = 0; else i++, j++, same++; }
		  if (same > 3) i -= same - 3, j -= same - 3;
		  pf("@@ -%u", i > a0 ? a0 + 1 : a0); if (i - a0 != 1) pf(",%u", i - a0);
		  pf(" +%u", j > b0 ? b0 + 1 : b0); if (j - b0 != 1) pf(",%u", j - b0);
		  ps(" @@\n");
		  for (x = a0, y = b0; x < i || y < j; ) if (x < i && chg[0][x]) show('-', at[0], x++, e0); else if (y < j && chg[1][y]) show('+', at[1], y++, e1); else show(' ', at[0], x++, e0), y++; }
	}
	return 1;
}
/* ---- the manual: /usr/share/man.gz has "= NAME NAME..", then the text ---- */
struct page { const char *want; u8 on, bol, head, hit; char w[24]; u32 n; };
static int paged(struct z *z, const u8 *p, u32 n)
{
	struct page *g = z->who;
	for (; n--; p++) {
		int c = *p;
		if (g->bol && c == '=') { if (g->on) return 1; g->head = 1; g->n = 0; g->bol = 0; continue; }	/* the next page: enough */
		g->bol = c == '\n';
		if (g->head) { if (c > ' ') { if (g->n < 23) g->w[g->n++] = c; } else { g->w[g->n] = 0; if (g->n && !strcmp(g->w, g->want)) g->on = 1; g->n = 0; if (c == '\n') g->head = 0; } continue; }
		if (g->on) { if (g->hit != 2) ps("    "), g->hit = 2; pc(c); if (c == '\n') g->hit = 1; }
	}
	return 0;
}
int manual(const char *name)	/* prints what there is about a command; 1: something */
{
	struct z *z = zopen(); struct page g = { name, 0, 1, 0, 0, "", 0 }; int fd = sys(NR_open, "/usr/share/man.gz", 0, 0); if (!z || fd < 0) return 0;
	z->in = fd; z->sink = paged; z->who = &g; byte(z); byte(z); inflate(z); sys(NR_close, fd); zclose(z); return g.hit;
}
/* ---- backup, restore: all of /data as a .tgz for a computer. A restore is unpacked beside what is there and checked
 * to its last byte; only then, at the next start, init puts it in place (see storage() there) ---- */
int backup_main(int c, char **v)
{
	struct tar *t = (struct tar *)more(sizeof *t); char *path = more(4096), n[NAMELEN] = "", *x = scratch + 600; int r = 0; struct stat64 st; struct ts now; struct when w; char rb[80]; u32 l;
	if (c > 2) return usage(); if (sys(201)) return bad("only root may do this"); if (!t || !path || !(t->d = (struct d *)more(sizeof *t->d))) return fail("backup", 12);
	t->fd = 1; if (c > 1 && strcmp(v[1], "-")) { if ((t->fd = sys(NR_open, v[1], 01101, 0600)) < 0) return fail(v[1], t->fd); sys(197, t->fd, &st); t->self = st.ino_; }
	else if (term(1, NULL)) return bad("this is for a file on another computer: ssh root@pico.local backup > pico.tgz"); else { int k = sys(NR_open, "/dev/kmsg", 1, 0); if (k >= 0) sys(NR_dup2, k, 2), sys(NR_close, k); }	/* over SSH, errors would land between the data: they are for dmesg */
	t->d->out = t->fd; begin(t->d); sys(NR_sync);
	sys(NR_clock_gettime, 0, &now); when(now.s, tzrule(rb), &w); load("/etc/hostname", n, 24); for (l = 0; n[l] > ' '; l++) ; n[l] = 0;
	flush(); { int p[2]; if (sys(NR_pipe2, p, 02000000) < 0) return 1; ofd = p[1]; pf("PicoLinux %s, %s, ", VERSION, n[0] ? n : "pico"); stamp("%F %H:%M", now.s, &w); pc('\n'); flush(); ofd = 1; l = sys(NR_read, p[0], x, 200); sys(NR_close, p[0]); sys(NR_close, p[1]); }
	memcpy(t->b, MARK, sizeof MARK); octal(t->b + 100, 8, 0600); octal(t->b + 108, 8, 0); octal(t->b + 116, 8, 0); octal(t->b + 124, 12, l); octal(t->b + 136, 12, now.s); t->b[156] = '0'; memcpy(t->b + 257, "ustar", 6); memcpy(t->b + 263, "00", 2); put(t);
	memset(t->b, 0, 512); memcpy(t->b, x, l); tput(t, t->b, 512); sys(NR_chdir, "/"); n[0] = 0;
	while (nextname("/data", ALL, n, n) > 0) if (strncmp(n, ".update", 7) && strncmp(n, ".restore", 8)) { memcpy(path, "data/", 5); memcpy(path + 5, n, strlen(n) + 1); r |= tadd(t, path, 1024); }
	memset(t->b, 0, 512); tput(t, t->b, 512); tput(t, t->b, 512); finish(t->d);
	if (t->fd != 1 || r) ofd = 2, pf("%u files and directories%s. Your Wi-Fi password and keys are among them: keep it where others do not look.\n", t->count, r ? ", but NOT all of them" : ""); flush(); ofd = 1; return r;
}
int restore_main(int c, char **v)
{
	u32 f = opts(&c, &v, "nf", NULL); struct tar *t = (struct tar *)more(sizeof *t); struct z *q = zopen(); long r; char *rm[] = { "rm", "-rf", "/data/.restore", NULL }, *boot[] = { "reboot", NULL }; int bad_;
	if (c > 1) return usage(); if (sys(201)) return bad("only root may do this"); if (!t || !q) return fail("restore", 12);
	if (c && strcmp(v[0], "-")) { if ((q->in = sys(NR_open, v[0], 0, 0)) < 0) return fail(v[0], q->in); } else if (term(0, NULL)) return bad("this reads a file from another computer: ssh root@pico.local restore < pico.tgz");
	t->keep = 1; t->out = -1; q->sink = zfeed; q->who = t; if (f & 1) t->list = 1; else if (f & 2) t->print = 1, sys(NR_chdir, "/"); else { run(rm); if ((r = sys(NR_mkdir, "/data/.restore", 0700)) < 0 || (r = sys(NR_chdir, "/data/.restore")) < 0) return fail("/data/.restore", r); }
	bad_ = byte(q) != 0x1f || byte(q) != 0x8b ? bad("this is no backup of PicoLinux") : inflate(q) ? t->err ? 1 : bad("the file is damaged, or not complete") : t->err || t->left || t->fill;
	pf("%u files and directories, %u KB. ", t->count, (t->bytes + 1023) / 1024);
	if (f & 1) { ps(bad_ ? "NOT usable.\n" : "Complete and undamaged.\n"); return bad_; }
	if (bad_ && !(f & 2)) { ps("Nothing was changed.\n"); flush(); sys(NR_chdir, "/"); run(rm); ofd = 2; ps("When there is no room beside what is there: restore -n looks whether the file is good, restore -f then writes over the old files.\n"); return 1; }
	if (!(f & 2)) { sys(NR_chdir, "/"); sys(NR_sync); if ((r = sys(NR_rename, "/data/.restore", "/data/.restored")) < 0) return fail("/data/.restored", r); }
	ps(bad_ ? "NOT everything could be read; what was there before is written over in part.\n" : "The board starts again and has them.\n"); flush(); sys(NR_sync); return bad_ ? 1 : run(boot);
}
/* ---- unzip: what telephones and other computers send ---- */
static u32 le_(const u8 *p, int n) { u32 v = 0; while (n--) v = v << 8 | p[n]; return v; }
static int nowhere(struct z *z, const u8 *p, u32 n) { (void)z; (void)p; (void)n; return 0; }
int unzip_main(int c, char **v)
{
	const char *a[1] = { NULL }; u32 f = opts(&c, &v, "lopqd:", a), n = 0, total = 0; struct z *z; char *nm = scratch; int ret = 0; long r; if (!c) return usage(); if (!(z = zopen())) return fail("unzip", 12);
	if (strcmp(v[0], "-") && (z->in = sys(NR_open, v[0], 0, 0)) < 0) return fail(v[0], z->in); if (a[0]) { sys(NR_mkdir, a[0], 0755); if ((r = sys(NR_chdir, a[0])) < 0) return fail(a[0], r); }
	for (;;) {
		u8 h[30]; u32 i, l, x, size, sum, way, flags; int out = -1, k, want = c < 2; char *q; struct stat64 st;
		for (i = 0; i < 30; i++) { if ((k = byte(z)) < 0) break; h[i] = k; if (i == 3 && le_(h, 4) != 0x04034b50) break; }
		if (i < 30) { if (!n && (i < 3 || le_(h, 2) != 0x4b50)) return bad("this is no .zip file"); break; }	/* the list of contents at its end repeats what we have seen */
		flags = le_(h + 6, 2); way = le_(h + 8, 2); sum = le_(h + 14, 4); size = le_(h + 18, 4); l = le_(h + 26, 2); x = le_(h + 28, 2); if (l > 250) return bad("a name is too long"); n++;
		for (i = 0; i < l; i++) nm[i] = byte(z); nm[l] = 0; while (x--) byte(z); while (*nm == '/') memmove(nm, nm + 1, strlen(nm));
		for (i = 1; i < (u32)c; i++) { char pat[128]; if (strlen(v[i]) < 128) { memcpy(pat, v[i], strlen(v[i]) + 1); globbed(pat); want |= fits(pat, nm); } }
		if (flags & 1) return bad("this one has a password, which is not possible here"); if (way != 8 && (way || flags & 8)) return bad("this kind of packing is not known here");
		for (q = nm; *q; ) { if (q[0] == '.' && q[1] == '.' && (!q[2] || q[2] == '/')) want = 0, ret = bad("a name with .. was left out"); while (*q && *q != '/') q++; while (*q == '/') q++; }
		z->sink = nowhere; if (want && !(f & 1)) {
			if (f & 4) out = 1; else { parents(nm); if (l && nm[strlen(nm) - 1] == '/') ; else if (!(f & 2) && sys(NR_lstat64, nm, &st) >= 0) ret = complain(nm, "exists already; -o replaces"); else { sys(NR_unlink, nm); if ((out = sys(NR_open, nm, 01101, 0644)) < 0) ret = fail(nm, out); } }
			if (out >= 0) z->out = out, z->sink = tofd;
		}
		if (way) { if (blocks(z)) { ret = complain(nm, "the packed data is damaged"); break; } }
		else { z->crc = z->w = z->bits = z->nbits = 0; for (i = size; i && !z->bad; i--) { k = byte(z); if (k < 0) z->bad = 1; else outb(z, k); } if (z->w & 32767) window(z); if (z->bad) { ret = complain(nm, "the file ends too early"); break; } }
		if (flags & 8) { for (i = 0; i < 4; i++) h[i] = take(z, 8); if (le_(h, 4) == 0x08074b50) for (i = 0; i < 4; i++) h[i] = take(z, 8); sum = le_(h, 4); for (i = 0; i < 8; i++) take(z, 8); }
		if (sum != z->crc) ret = complain(nm, "the packed data is damaged");
		if (out > 2) sys(NR_close, out); total += z->w; if (want && f & 1) pf("%9u  %s\n", z->w, nm); else if (want && !(f & 12) && out > 2) pf("  %s\n", nm); flush();
	}
	if (f & 1) pf("%9u  in %u\n", total, n); return ret;
}
