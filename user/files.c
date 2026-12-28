/* commands for files and directories */
#include "pico.h"
#define PATHLEN 256
#define PB scratch			/* the path being walked */
#define PB2 (scratch + PATHLEN)		/* a second one, for copies */
#define IO (scratch + 2 * PATHLEN)	/* data on its way */
#define IOLEN 1024

static const char *base(const char *p) { const char *b = p; for (; *p; p++) if (*p == '/' && p[1] && p[1] != '/') b = p + 1; return b; }
static int setpath(char *b, const char *s) { u32 n = strlen(s); if (n >= PATHLEN) return fail(s, 36); memcpy(b, s, n + 1); while (n > 1 && b[n - 1] == '/') b[--n] = 0; return 0; }
static int join(char *b, const char *name)
{ u32 n = strlen(b), l = strlen(name); if (n + l + 2 > PATHLEN) return -1; if (n && b[n - 1] != '/') b[n++] = '/'; memcpy(b + n, name, l + 1); return 0; }
/* Calls f for the path and everything below it: before the contents of a directory (after = 0; a
 * result of 1 leaves them out) and behind them (after = 1). */
typedef int (*visit)(char *path, struct stat64 *st, int after, int depth);
static int walk(char *path, visit f, int depth)
{
	struct stat64 st; char name[NAMELEN] = ""; u32 n = strlen(path); long r; int ret = 0;
	if ((r = sys(NR_lstat64, path, &st)) < 0) return fail(path, r);
	r = f(path, &st, 0, depth); if (r) return r > 1;
	if (!ISDIR(st.mode)) return 0;
	if (depth > 9) return fail(path, 40);
	while ((r = nextname(path, ALL, name, name)) > 0) { if (join(path, name)) { ret = fail(path, 36); continue; } ret |= walk(path, f, depth + 1); path[n] = 0; }
	if (r < 0) ret = fail(path, r);
	return ret | (f(path, &st, 1, depth) > 1);
}
/* ---- ls ---- */
enum { L_L = 1, L_A = 2, L_a = 4, L_1 = 8, L_h = 16, L_R = 32, L_d = 64, L_F = 128, L_r = 256, L_t = 512, L_S = 1024, L_i = 2048 };
static void human(u32 v, u32 unit, char *b)	/* v units of 1024^unit bytes: 1.5M */
{
	u32 r = 0; char *p = b + 7;
	while (v >= 1000) r = v % 1024 * 10 / 1024, v = v / 1024 + 0, unit++;
	*p = 0; if (unit) *--p = "BKMGT"[unit];
	if (unit && v < 10 && r) *--p = '0' + r, *--p = '.';
	do *--p = '0' + v % 10; while (v /= 10);
	memmove(b, p, b + 8 - p);
}
static void perms(u32 m, char *s)
{
	int i; const char *t = "rwxrwxrwx";
	s[0] = ISDIR(m) ? 'd' : ISLNK(m) ? 'l' : ISCHR(m) ? 'c' : (m & S_IFMT) == 0060000 ? 'b' : (m & S_IFMT) == 0010000 ? 'p' : (m & S_IFMT) == 0140000 ? 's' : '-';
	for (i = 0; i < 9; i++) s[i + 1] = m & (256 >> i) ? t[i] : '-';
	if (m & 01000) s[9] = m & 1 ? 't' : 'T';
	s[10] = 0;
}
static void colored(const char *name, u32 mode, u32 f, int color)
{
	const char *c = !color ? NULL : ISDIR(mode) ? "1;34" : ISLNK(mode) ? "1;36" : ISCHR(mode) ? "1;33" : ISREG(mode) && mode & 0111 ? "1;32" : NULL;
	if (c) pf("\033[%sm%s\033[0m", c, name); else ps(name);
	if (f & L_F) { if (ISDIR(mode)) pc('/'); else if (ISLNK(mode)) pc('@'); else if (ISREG(mode) && mode & 0111) pc('*'); }
}
static void ls_long(const char *path, const char *name, u32 f, int color, u32 now, const char *rule)
{
	struct stat64 st; struct when w; char b[12]; long r; char *const t = IO;
	if ((r = sys(NR_lstat64, path, &st)) < 0) { fail(path, r); return; }
	if (f & L_i) pf("%6u ", (u32)st.ino);
	{ char u[16], g[16]; ownername(st.uid, 0, u); ownername(st.gid, 1, g); perms(st.mode, b); pf("%s %2u %s %s ", b, st.nlink, u, g); }
	if (ISCHR(st.mode)) pf("%3u,%3u ", (u32)st.rdev >> 8, (u32)st.rdev & 255);
	else if (f & L_h) human(st.size, 0, b), pf("%5s ", b);
	else pf("%7u ", (u32)st.size);
	when(st.mt, rule, &w); stamp("%b %e ", st.mt, &w);
	if (st.mt > now || now - st.mt > 15552000) pf(" %d ", w.y); else pf("%02d:%02d ", w.h, w.mi);
	colored(name, st.mode, f, color);
	if (ISLNK(st.mode) && (r = sys(NR_readlink, path, t, 255)) > 0) { t[r] = 0; pf(" -> %s", t); }
	pc('\n');
}
static int cmp_names(const char *a, const char *b, u32 f)	/* entries: 4 bytes to sort by, type, name */
{
	u32 x, y; int r = 0;
	if (f & (L_t | L_S)) { memcpy(&x, a, 4); memcpy(&y, b, 4); r = x < y ? 1 : x > y ? -1 : 0; }
	if (!r) r = strcmp(a + 5, b + 5);
	return f & L_r ? -r : r;
}
static int ls_dir(char *path, u32 f, int color, u32 width, int title)
{
	long r, o; int fd = sys(NR_open, path, 040000, 0), ret = 0; u32 size = 8192, end = 0, n = 0, i, j, gap, max = 0, len = strlen(path), cols, rows, now = 0; char *b, rb[80]; u32 *at; struct ts t; const char *rule = NULL;
	if (fd < 0) return fail(path, fd);
	b = (char *)sys(NR_mmap2, 0, size, 3, 0x22, -1, 0); if (BADPTR(b)) return fail(path, 12);
	while ((r = sys(NR_getdents64, fd, IO, IOLEN)) > 0)
		for (o = 0; o < r; ) {
			struct dirent64 *e = (void *)(IO + o); u32 l = strlen(e->name), key = 0; struct stat64 st; o += e->reclen;
			if (e->name[0] == '.' && !(f & L_a) && (!(f & L_A) || !e->name[1] || (e->name[1] == '.' && !e->name[2]))) continue;
			if (end + l + 6 + 4 * (n + 1) > size - 4) {	/* names grow up, their places grow down */
				char *m = (char *)sys(NR_mmap2, 0, size * 2, 3, 0x22, -1, 0); if (BADPTR(m)) { ret = fail(path, 12); break; }
				memcpy(m, b, end); memcpy(m + size * 2 - 4 * n, b + size - 4 * n, 4 * n); sys(NR_munmap, b, size); b = m; size *= 2;
			}
			if (f & (L_t | L_S) && !join(path, e->name)) { if (sys(NR_lstat64, path, &st) >= 0) key = f & L_t ? st.mt : (u32)st.size; path[len] = 0; }
			memcpy(b + end, &key, 4); b[end + 4] = e->type; memcpy(b + end + 5, e->name, l + 1);
			n++; ((u32 *)(b + size))[-(int)n] = end; end += l + 6; if (l > max) max = l;
		}
	sys(NR_close, fd);
	at = (u32 *)(b + size) - n;
	for (gap = n / 2; gap; gap /= 2) for (i = gap; i < n; i++) { u32 x = at[i]; for (j = i; j >= gap && cmp_names(b + at[j - gap], b + x, f) > 0; j -= gap) at[j] = at[j - gap]; at[j] = x; }
	if (title) pf("%s:\n", path);
	if (f & L_L) { sys(NR_clock_gettime, 0, &t); now = t.s; rule = tzrule(rb); for (i = j = 0; i < n; i++) { struct stat64 st; if (!join(path, b + at[i] + 5)) { if (sys(NR_lstat64, path, &st) >= 0 && ISREG(st.mode)) j += ((u32)st.size + 1023) / 1024; path[len] = 0; } } pf("total %u\n", j); }
	cols = f & (L_L | L_1) || !width ? 1 : width / (max + 2 + !!(f & L_F)); if (!cols) cols = 1;
	rows = (n + cols - 1) / cols;
	for (i = 0; i < rows; i++) {
		for (j = i; j < n; j += rows) {
			const char *name = b + at[j] + 5; struct stat64 st; u32 mode = b[at[j] + 4] << 12, pad;
			if (join(path, name)) continue;
			if (f & L_L) { ls_long(path, name, f, color, now, rule); path[len] = 0; continue; }
			if ((color || f & (L_F | L_i)) && sys(NR_lstat64, path, &st) >= 0) { mode = st.mode; if (f & L_i) pf("%6u ", (u32)st.ino); }
			path[len] = 0; colored(name, mode, f, color);
			if (j + rows < n) for (pad = strlen(name) + (f & L_F && !(ISREG(mode) && !(mode & 0111))); pad < max + 2 + !!(f & L_F); pad++) pc(' ');
		}
		if (!(f & L_L)) pc('\n');
	}
	if (f & L_R) for (i = 0; i < n; i++) { const char *name = b + at[i] + 5; if (b[at[i] + 4] != 4 || !strcmp(name, ".") || !strcmp(name, "..") || join(path, name)) continue; pc('\n'); ret |= ls_dir(path, f, color, width, 1); path[len] = 0; }
	sys(NR_munmap, b, size); return ret;
}
int ls_main(int c, char **v)
{
	struct stat64 st; int i, ret = 0, dirs = 0, shown = 0; u32 width_ = width(1), tty = !!width_; char rb[80]; const char *rule = NULL; struct ts t; long r;
	u32 f = opts(&c, &v, "lAa1hRdFrtSi", NULL) | (me[1] == 'l' ? L_L : 0), width = width_; char *here[] = { ".", NULL };
	if (!c) v = here, c = 1;
	sys(NR_clock_gettime, 0, &t); if (f & L_L) rule = tzrule(rb);
	for (i = 0; i < c; i++) {		/* plain files first */
		if ((r = sys(f & (L_L | L_d) ? NR_lstat64 : NR_stat64, v[i], &st)) < 0 && (r = sys(NR_lstat64, v[i], &st)) < 0) { ret = fail(v[i], r); v[i] = NULL; continue; }
		if (ISDIR(st.mode) && !(f & L_d)) { dirs++; continue; }
		if (f & L_L) ls_long(v[i], v[i], f, tty, t.s, rule); else colored(v[i], st.mode, f, tty), ps("\n");
		v[i] = NULL; shown++;
	}
	for (i = 0; i < c; i++) if (v[i]) { if (shown++) pc('\n'); if (!setpath(PB, v[i])) ret |= ls_dir(PB, f, tty, width, c > 1 || f & L_R); }
	(void)dirs; return ret ? 2 : 0;
}
/* ---- cp, mv, rm ---- */
static u32 cf; static u32 cskip;		/* options; length of the source path that is replaced */
enum { C_r = 1, C_R = 2, C_a = 4, C_f = 8, C_v = 16, C_p = 32, C_n = 64, C_i = 128 };
static int yes(const char *what, const char *name)
{ char a[8]; long r; flush(); ofd = 2; pf("%s: %s '%s'? ", me, what, name); flush(); ofd = 1; r = sys(NR_read, 0, a, 8); return r > 0 && (a[0] | 32) == 'y'; }
static int copyfile(const char *from, const char *to, struct stat64 *st)
{
	int a, b; long r, w; struct stat64 d;
	if (sys(NR_stat64, to, &d) >= 0) {
		if (d.ino == st->ino && d.dev == st->dev) { flush(); ofd = 2; pf("%s: '%s' and '%s' are the same file\n", me, from, to); flush(); ofd = 1; return 2; }
		if (cf & C_n || (cf & C_i && !yes("overwrite", to))) return 0;
	}
	if ((a = sys(NR_open, from, 0, 0)) < 0) return fail(from, a) + 1;
	if ((b = sys(NR_open, to, 01101, st->mode & 0777)) < 0) { sys(NR_close, a); return fail(to, b) + 1; }
	while ((r = sys(NR_read, a, IO, IOLEN)) > 0) if ((w = tofile(b, IO, r))) { r = w; break; }
	if ((w = tofile(b, NULL, 0)) && r >= 0) r = w;
	sys(NR_close, a); sys(NR_close, b);
	if (r >= 0 && cf & (C_p | C_a)) { struct ts t[2] = { { st->at, 0 }, { st->mt, 0 } }; sys(NR_utimensat, -100, to, t, 0); }
	return r < 0 ? fail(to, r) + 1 : 0;
}
static int copy1(char *path, struct stat64 *st, int after, int depth)
{
	u32 n = strlen(PB2); int r = 0; char l[128]; long k;
	if (n + strlen(path + cskip) >= PATHLEN) return fail(path, 36) + 1;
	memcpy(PB2 + n, path + cskip, strlen(path + cskip) + 1);
	if (after) ;
	else if (ISDIR(st->mode)) { if ((k = sys(NR_mkdir, PB2, st->mode & 0777)) < 0 && k != -17) r = fail(PB2, k) + 1; }
	else if (ISLNK(st->mode)) { if ((k = sys(NR_readlink, path, l, 127)) > 0) { l[k] = 0; sys(NR_unlink, PB2); if ((k = sys(NR_symlink, l, PB2)) < 0) r = fail(PB2, k) + 1; } }
	else if (ISREG(st->mode)) r = copyfile(path, PB2, st);
	else { r = bad("special files are left out"); r = 0; }
	if (!r && cf & C_v && !after) pf("'%s' -> '%s'\n", path, PB2);
	PB2[n] = 0; (void)depth; return r;
}
static int target(const char *from, const char *to, int into)	/* PB2 = to, or to/name-of-from */
{ return setpath(PB2, to) || (into && join(PB2, base(from)) && fail(to, 36)) || (into && PB2[strlen(PB2) - 1] == '/' && (PB2[strlen(PB2) - 1] = 0)); }
int cp_main(int c, char **v)
{
	struct stat64 st, d; int i, ret = 0, into; long r;
	cf = opts(&c, &v, "rRafvpni", NULL); if (c < 2) return usage();
	into = sys(NR_stat64, v[c - 1], &d) >= 0 && ISDIR(d.mode);
	if (c > 2 && !into) return fail(v[c - 1], 20);
	for (i = 0; i < c - 1; i++) {
		if (setpath(PB, v[i]) || target(v[i], v[c - 1], into)) { ret = 1; continue; }
		if ((r = sys(NR_stat64, PB, &st)) < 0) { ret = fail(v[i], r); continue; }
		if (ISDIR(st.mode)) {
			if (!(cf & (C_r | C_R | C_a))) { flush(); ofd = 2; pf("cp: -r not specified; omitting directory '%s'\n", v[i]); flush(); ofd = 1; ret = 1; continue; }
			cskip = strlen(PB); if (!strncmp(PB2, PB, cskip) && (!PB2[cskip] || PB2[cskip] == '/')) { ret = bad("cannot copy a directory into itself"); continue; }
			ret |= walk(PB, copy1, 0);
		} else { cskip = strlen(PB); ret |= !!copy1(PB, &st, 0, 0); }
	}
	return ret;
}
static int rm1(char *path, struct stat64 *st, int after, int depth)
{
	long r; (void)depth;
	if (ISDIR(st->mode) && !after) return cf & 4 && !yes("descend into directory", path);
	if (cf & 4 && !yes("remove", path)) return 1;
	r = sys(ISDIR(st->mode) ? NR_rmdir : NR_unlink, path);
	if (r < 0) return fail(path, r) + 1;
	if (cf & 16) pf("removed '%s'\n", path);
	return 0;
}
int rm_main(int c, char **v)
{
	int i, ret = 0; long r; struct stat64 st; const char *b;
	cf = opts(&c, &v, "rRifvd", NULL); if (cf & 8) cf &= ~4;
	if (!c) return cf & 8 ? 0 : usage();
	for (i = 0; i < c; i++) {
		if (setpath(PB, v[i])) { ret = 1; continue; }
		b = base(PB); if (!strcmp(b, ".") || !strcmp(b, "..") || !strcmp(PB, "/")) { ret = bad("refusing to remove '.', '..' or '/'"); continue; }
		if ((r = sys(NR_lstat64, PB, &st)) < 0) { if (!(cf & 8 && r == -2)) ret = fail(PB, r); continue; }
		if (ISDIR(st.mode) && !(cf & 3)) { if (cf & 32) ret |= rm1(PB, &st, 1, 0) > 1; else ret = fail(PB, 21); continue; }
		ret |= walk(PB, rm1, 0);
	}
	return ret;
}
int mv_main(int c, char **v)
{
	struct stat64 st, d; int i, ret = 0, into; long r; u32 f = opts(&c, &v, "fivn", NULL); if (c < 2) return usage();
	into = sys(NR_stat64, v[c - 1], &d) >= 0 && ISDIR(d.mode);
	if (c > 2 && !into) return fail(v[c - 1], 20);
	for (i = 0; i < c - 1; i++) {
		if (setpath(PB, v[i]) || target(v[i], v[c - 1], into)) { ret = 1; continue; }
		if ((r = sys(NR_lstat64, PB, &st)) < 0) { ret = fail(v[i], r); continue; }
		if (sys(NR_lstat64, PB2, &d) >= 0) { if (f & 8 || (f & 2 && !yes("overwrite", PB2))) continue; }
		r = sys(NR_rename, PB, PB2);
		if (r == -18) {		/* another file system: copy, then remove */
			cf = C_a; cskip = strlen(PB); if (walk(PB, copy1, 0)) { ret = 1; continue; }
			cf = 0; r = 0; ret |= walk(PB, rm1, 0);
		}
		if (r < 0) ret = fail(PB2, r); else if (f & 4) pf("renamed '%s' -> '%s'\n", v[i], PB2);
	}
	return ret;
}
int mkdir_main(int c, char **v)
{
	const char *m[1] = { NULL }; u32 f = opts(&c, &v, "pvm:", m); int i, ret = 0; long r; char *p; struct stat64 st;
	if (!c) return usage();
	for (i = 0; i < c; i++) {
		if (setpath(PB, v[i])) { ret = 1; continue; }
		if (f & 1) for (p = PB + 1; (p = strchr(p, '/')); p++) { *p = 0; sys(NR_mkdir, PB, 0755); *p = '/'; }
		r = sys(NR_mkdir, PB, 0755);
		if (r < 0 && !(f & 1 && r == -17 && sys(NR_stat64, PB, &st) >= 0 && ISDIR(st.mode))) ret = fail(PB, r); else if (f & 2) pf("mkdir: created directory '%s'\n", PB);
	}
	return ret;
}
int rmdir_main(int c, char **v)
{ int i, ret = 0; long r; opts(&c, &v, "", NULL); if (!c) return usage(); for (i = 0; i < c; i++) if ((r = sys(NR_rmdir, v[i])) < 0) ret = fail(v[i], r); return ret; }
int touch_main(int c, char **v)
{
	int i, fd, ret = 0; long r; u32 f = opts(&c, &v, "c", NULL); if (!c) return usage();
	for (i = 0; i < c; i++) {
		if ((r = sys(NR_utimensat, -100, v[i], NULL, 0)) >= 0) continue;
		if (r != -2) { ret = fail(v[i], r); continue; }
		if (f & 1) continue;
		if ((fd = sys(NR_open, v[i], 0101, 0644)) < 0) ret = fail(v[i], fd); else sys(NR_close, fd);
	}
	return ret;
}
int ln_main(int c, char **v)
{
	struct stat64 d; int i, ret = 0, into; long r; u32 f = opts(&c, &v, "sfnv", NULL); const char *to;
	if (!c) return usage();
	to = c > 1 ? v[--c] : "."; into = sys(f & 4 ? NR_lstat64 : NR_stat64, to, &d) >= 0 && ISDIR(d.mode);
	for (i = 0; i < c; i++) {
		if (target(v[i], to, into)) { ret = 1; continue; }
		if (f & 2) sys(NR_unlink, PB2);
		if ((r = sys(f & 1 ? NR_symlink : NR_link, v[i], PB2)) < 0) ret = fail(PB2, r); else if (f & 8) pf("'%s' -> '%s'\n", PB2, v[i]);
	}
	return ret;
}
static const char *newmode;
static u32 changed(u32 m, const char *s)	/* 755, u+x, go-w, a=r,.. */
{
	if (*s >= '0' && *s <= '7') { u32 n = 0; while (*s >= '0' && *s <= '7') n = n * 8 + *s++ - '0'; return n; }
	for (; *s; s += *s == ',') {
		u32 who = 0, bits; char op;
		for (; strchr("ugoa", *s) && *s; s++) who |= *s == 'u' ? 0700 : *s == 'g' ? 070 : *s == 'o' ? 07 : 0777;
		if (!who) who = 0777;
		if (!(op = *s) || !strchr("+-=", op)) return ~0u;
		for (bits = 0, s++; *s && *s != ','; s++) bits |= *s == 'r' ? 0444 : *s == 'w' ? 0222 : *s == 'x' ? 0111 : *s == 'X' ? (m & 0111 || ISDIR(m) ? 0111 : 0) : 0;
		m = op == '+' ? m | (bits & who) : op == '-' ? m & ~(bits & who) : (m & ~who) | (bits & who);
	}
	return m & 07777;
}
static int chmod1(char *path, struct stat64 *st, int after, int depth)
{ long r; u32 m; (void)depth; if (after || ISLNK(st->mode)) return 0; m = changed(st->mode, newmode); if ((r = m == ~0u ? -22 : sys(NR_chmod, path, m)) < 0) return fail(path, r) + 1; return 0; }
int chmod_main(int c, char **v)
{
	int i, ret = 0, rec = c > 1 && !strcmp(v[1], "-R"); struct stat64 st; long r;
	v += 1 + rec; c -= 1 + rec; if (c < 2) return usage();
	newmode = v[0];
	for (i = 1; i < c; i++) { if (setpath(PB, v[i])) ret = 1; else if (rec) ret |= walk(PB, chmod1, 0); else if ((r = sys(NR_stat64, PB, &st)) < 0) ret = fail(PB, r); else ret |= !!chmod1(PB, &st, 0, 0); }
	return ret;
}
int stat_main(int c, char **v)
{
	struct stat64 st; struct when w; char b[80], m[12]; const char *rule = tzrule(b), *kind; int i, ret = 0; long r;
	opts(&c, &v, "", NULL); if (!c) return usage();
	for (i = 0; i < c; i++) {
		if ((r = sys(NR_lstat64, v[i], &st)) < 0) { ret = fail(v[i], r); continue; }
		kind = ISDIR(st.mode) ? "directory" : ISLNK(st.mode) ? "symbolic link" : ISCHR(st.mode) ? "character special file" : ISREG(st.mode) ? st.size ? "regular file" : "regular empty file" : "special file";
		perms(st.mode, m);
		pf("  File: %s\n  Size: %-10u Blocks: %-6u IO Block: %-6u %s\nInode: %-10u Links: %u\nAccess: (%04o/%s)  Uid: (0/root)  Gid: (0/root)\n", v[i], (u32)st.size, (u32)st.blocks, st.blksize, kind, (u32)st.ino, st.nlink, st.mode & 07777, m);
		when(st.at, rule, &w); ps("Access: "); stamp("%F %T %z\n", st.at, &w);
		when(st.mt, rule, &w); ps("Modify: "); stamp("%F %T %z\n", st.mt, &w);
		when(st.ct, rule, &w); ps("Change: "); stamp("%F %T %z\n", st.ct, &w);
	}
	return ret;
}
/* ---- find, du, df ---- */
static struct { char **expr; int max, any; } fs_;
static int icmp(char *pat, const char *s, int ic, char *b)
{ u32 i; if (!ic) return fits(pat, s); for (i = 0; s[i] && i < NAMELEN - 1; i++) b[i] = s[i] >= 'A' && s[i] <= 'Z' ? s[i] | 32 : s[i]; b[i] = 0; return fits(pat, b); }
static struct { char *path; struct stat64 *st; int depth, ret; } f1_;
static int wanted(char ***pe, int go)	/* A B -o C, up to a bracket: does the file fit? Words are stepped over when go is 0 */
{
	char **e = *pe, low[NAMELEN], *a, *path = f1_.path; struct stat64 *st = f1_.st; int hit = 0, ok = go, not = 0, t; const char *n = base(path);
	for (; (a = *e) && strcmp(a, ")"); e++) {
		if (!strcmp(a, "!") || !strcmp(a, "-not")) { not ^= 1; continue; }
		if (!strcmp(a, "-o") || !strcmp(a, "-or")) { hit |= ok; ok = go && !hit; continue; }
		if (!strcmp(a, "-a") || !strcmp(a, "-and")) continue;
		if (!strcmp(a, "(")) { e++; t = wanted(&e, ok); if (!*e) break; }
		else if (!strcmp(a, "-name") || !strcmp(a, "-iname")) t = icmp(*++e, n, a[1] == 'i', low);
		else if (!strcmp(a, "-path")) t = fits(*++e, path);
		else if (!strcmp(a, "-type")) { e++; t = **e == 'f' ? ISREG(st->mode) : **e == 'd' ? ISDIR(st->mode) : **e == 'l' ? ISLNK(st->mode) : **e == 'c' ? ISCHR(st->mode) : 0; }
		else if (!strcmp(a, "-size")) { const char *q = *++e, *u; u32 v = num(q + (*q == '+' || *q == '-'), &u), s = st->size; s = *u == 'c' ? s : *u == 'k' ? (s + 1023) / 1024 : *u == 'M' ? (s + 1048575) >> 20 : (s + 511) / 512; t = *q == '+' ? s > v : *q == '-' ? s < v : s == v; }
		else if (!strcmp(a, "-mtime") || !strcmp(a, "-mmin")) { const char *q = *++e; struct ts now; u32 v = num(q + (*q == '+' || *q == '-'), NULL), s; sys(NR_clock_gettime, 0, &now); s = (u32)now.s > st->mt ? ((u32)now.s - st->mt) / (a[2] == 't' ? 86400 : 60) : 0; t = *q == '+' ? s > v : *q == '-' ? s < v : s == v; }
		else if (!strcmp(a, "-empty")) { char x[NAMELEN]; t = ISREG(st->mode) ? !st->size : ISDIR(st->mode) && nextname(path, ALL, "", x) == 0; }
		else if (!strcmp(a, "-newer")) { struct stat64 o; t = sys(NR_stat64, *++e, &o) >= 0 && st->mt > o.mt; }
		else if (!strcmp(a, "-maxdepth") || !strcmp(a, "-mindepth")) { t = a[2] == 'a' || f1_.depth >= (int)num(e[1], NULL); e++; }
		else if (!strcmp(a, "-print")) { if (ok) pf("%s\n", path); t = 1; }
		else if (!strcmp(a, "-print0")) { if (ok) ps(path), pc(0); t = 1; }
		else if (!strcmp(a, "-delete")) { t = 1; if (ok) { long r = sys(ISDIR(st->mode) ? NR_rmdir : NR_unlink, path); t = r >= 0; if (r < 0) f1_.ret = fail(path, r) + 1; } }
		else if (!strcmp(a, "-exec")) {	/* the words up to ; with {} replaced */
			char *w[24]; int k = 0; for (e++; *e && strcmp(*e, ";") && strcmp(*e, "+"); e++) if (k < 23) w[k++] = strcmp(*e, "{}") ? *e : path;
			w[k] = NULL; t = ok && k && !run(w); if (!*e) e--;
		}
		else { flush(); fail(a, 22); sys(NR_exit, 1); return 2; }
		if (ok) ok = t ^ not;
		not = 0;
	}
	*pe = e; return hit | ok;
}
static int find1(char *path, struct stat64 *st, int after, int depth)
{
	char **e = fs_.expr; if (after) return 0;
	f1_.path = path; f1_.st = st; f1_.depth = depth; f1_.ret = 0;
	if (wanted(&e, 1) && !fs_.any) pf("%s\n", path);
	return f1_.ret > 1 ? f1_.ret : depth >= fs_.max;
}
int find_main(int c, char **v)
{
	int i, n, ret = 0; char *here[] = { ".", NULL }; char **from = v + 1;
	for (n = 1; n < c && v[n][0] != '-' && strcmp(v[n], "!") && strcmp(v[n], "("); n++) ;
	fs_.expr = v + n; fs_.max = 99; if (n == 1) from = here, n = 2;
	for (i = 0; fs_.expr[i]; i++) {
		char *a = fs_.expr[i];
		if (!strcmp(a, "-name") || !strcmp(a, "-iname") || !strcmp(a, "-path")) { char *q = fs_.expr[i + 1]; if (!q) return usage(); globbed(q); if (a[1] == 'i') for (; *q; q++) if (*q >= 'A' && *q <= 'Z') *q |= 32; i++; }
		else if (!strcmp(a, "-maxdepth") && fs_.expr[i + 1]) fs_.max = num(fs_.expr[++i], NULL);
		else if (!strcmp(a, "-print") || !strcmp(a, "-print0") || !strcmp(a, "-delete") || !strcmp(a, "-exec")) { fs_.any = 1; if (a[1] == 'e') while (fs_.expr[i + 1] && strcmp(fs_.expr[i], ";")) i++; }
		else if ((!strcmp(a, "-type") || !strcmp(a, "-size") || !strcmp(a, "-newer") || !strcmp(a, "-mindepth") || !strcmp(a, "-mtime") || !strcmp(a, "-mmin")) && !fs_.expr[++i]) return usage();
	}
	for (i = 0; i < n - 1; i++) { if (setpath(PB, from[i])) ret = 1; else ret |= walk(PB, find1, 0); }
	return ret;
}
static u32 kb[12]; static int deepest;
static void size_line(u32 k, const char *p) { char b[12]; if (cf & 2) human(k, 1, b), pf("%s\t%s\n", b, p); else pf("%u\t%s\n", k, p); }
static int du1(char *path, struct stat64 *st, int after, int depth)
{
	if (!after) { u32 k = ISDIR(st->mode) ? 0 : ((u32)st->size + 1023) / 1024; if (ISDIR(st->mode)) { kb[depth] = 0; return 0; } if (depth) kb[depth - 1] += k; if (!depth || (cf & 4)) size_line(k, path); return 0; }
	if (depth) kb[depth - 1] += kb[depth];
	if (!depth || (!(cf & 1) && depth <= deepest)) size_line(kb[depth], path);
	return 0;
}
int du_main(int c, char **v)
{
	int i, ret = 0; char *here[] = { ".", NULL }; const char *a[1] = { NULL }; cf = opts(&c, &v, "shakcd:", a); deepest = a[0] ? (int)num(a[0], NULL) : 99; if (!c) v = here, c = 1;
	for (i = 0; i < c; i++) if (setpath(PB, v[i])) ret = 1; else ret |= walk(PB, du1, 0);
	return ret;
}
int df_main(int c, char **v)
{
	struct { u32 type, bs; u64 blocks, bfree, bavail, files, ffree; u32 f[2], nl, fr, fl, sp[4]; } s; long n; char *p, *dev, *dir, *q, a[12], b[12], d[12]; int i, hit; u32 f = opts(&c, &v, "hkT", NULL);
	if ((n = load("/proc/mounts", IO, IOLEN)) < 0) return fail("/proc/mounts", n);
	pf("Filesystem     %s%s     Used Available Use%% Mounted on\n", f & 4 ? "Type " : "", f & 1 ? "     Size" : "1K-blocks");
	for (p = IO; *p; p = q + 1) {
		dev = p; if (!(q = strchr(p, '\n'))) break; *q = 0; dir = strchr(dev, ' '); if (!dir) break; *dir++ = 0; if ((p = strchr(dir, ' '))) *p++ = 0; else continue; if (strchr(p, ' ')) *strchr(p, ' ') = 0;
		for (hit = !c, i = 0; i < c; i++) { u32 l = strlen(dir); if (!strncmp(v[i], dir, l) && (l == 1 || !v[i][l] || v[i][l] == '/')) hit = 1; }
		if (!hit || sys(NR_statfs64, dir, 88, &s) < 0 || !s.blocks || strstr(dir, "/root") || !strcmp(dir, "/etc")) continue;
		u32 t = (u32)s.blocks * (s.bs / 1024) + (u32)s.blocks * (s.bs % 1024) / 1024, av = (u32)s.bavail * (s.bs / 1024), u = t - ((u32)s.bfree * (s.bs / 1024));
		if (f & 1) human(t, 1, a), human(u, 1, b), human(av, 1, d); else a[0] = 0;
		pf("%-14s ", dev); if (f & 4) pf("%-5s", p); dev = "";
		if (f & 1) pf("%s%9s %8s %9s %3u%% %s\n", dev, a, b, d, u + av ? (u * 100 + u + av - 1) / (u + av) : 0, dir); else pf("%s%9u %8u %9u %3u%% %s\n", dev, t, u, av, u + av ? (u * 100 + u + av - 1) / (u + av) : 0, dir);
	}
	return 0;
}
int mount_main(int c, char **v)
{
	const char *a[2] = { NULL, NULL }; u32 fl = 0; long r, n; const char *o;
	if (c == 1) { if ((n = load("/proc/mounts", IO, IOLEN)) < 0) return fail("/proc/mounts", n); { char *p = IO, *q; for (; *p; p = q + 1) { char *w[4]; int i; if (!(q = strchr(p, '\n'))) break; *q = 0; for (i = 0; i < 4 && p; i++) { w[i] = p; if ((p = strchr(p, ' '))) *p++ = 0; } if (i == 4) pf("%s on %s type %s (%s)\n", w[0], w[1], w[2], w[3]); } } return 0; }
	if (!strcmp(v[1], "--bind") && c == 4) { r = sys(NR_mount, v[2], v[3], NULL, 4096, 0); return r < 0 ? fail(v[3], r) : 0; }
	opts(&c, &v, "t:o:", a); if (c < 1 || c > 2) return usage();
	if ((o = a[1])) { if (strstr(o, "remount")) fl |= 32; if (!strncmp(o, "ro", 2) || strstr(o, ",ro")) fl |= 1; if (strstr(o, "bind")) fl |= 4096; }
	if (c == 1 && !(fl & 32)) return usage();
	r = sys(NR_mount, c == 2 ? v[0] : "none", v[c - 1], a[0], fl, 0); return r < 0 ? fail(v[c - 1], r) : 0;
}
int umount_main(int c, char **v) { int i, ret = 0; long r; opts(&c, &v, "", NULL); if (!c) return usage(); for (i = 0; i < c; i++) if ((r = sys(NR_umount2, v[i], 0)) < 0) ret = fail(v[i], r); return ret; }
int sync_main(int c, char **v) { (void)c; (void)v; sys(NR_sync); return 0; }
int basename_main(int c, char **v)
{ u32 n, k; const char *a[1] = { NULL }; opts(&c, &v, "as:", a); if (a[0]) { for (n = 0; n < (u32)c; n++) { if (setpath(PB, v[n])) return 1; { char *b = (char *)base(PB); u32 l = strlen(b); if ((k = strlen(a[0])) < l && !strcmp(b + l - k, a[0])) b[l - k] = 0; pf("%s\n", b); } } return !c; } v--; c++; if (c < 2 || setpath(PB, v[1])) return usage(); { char *b = (char *)base(PB); n = strlen(b); if (c > 2 && (k = strlen(v[2])) < n && !strcmp(b + n - k, v[2])) b[n - k] = 0; pf("%s\n", b); } return 0; }
int dirname_main(int c, char **v)
{ char *b; if (c < 2 || setpath(PB, v[1])) return usage(); b = (char *)base(PB); if (b == PB) ps(PB[0] == '/' ? "/" : "."); else { while (b > PB + 1 && b[-1] == '/') b--; *b = 0; ps(PB); } pc('\n'); return 0; }
int readlink_main(int c, char **v)	/* also realpath */
{
	u32 f = opts(&c, &v, "f", NULL); long r; if (!c) return usage();
	if (f & 1 || !strcmp(me, "realpath")) {	/* let the kernel resolve it: go there */
		struct stat64 st; char *b; if (setpath(PB, v[0])) return 1;
		if ((r = sys(NR_stat64, PB, &st)) < 0) return fail(v[0], r);
		if (ISDIR(st.mode)) { if ((r = sys(NR_chdir, PB)) < 0) return fail(v[0], r); sys(NR_getcwd, PB2, PATHLEN); pf("%s\n", PB2); return 0; }
		while ((r = sys(NR_readlink, PB, PB2, PATHLEN - 1)) > 0) { PB2[r] = 0; if (PB2[0] == '/') memcpy(PB, PB2, r + 1); else { b = (char *)base(PB); *b = 0; if (strlen(PB) + r >= PATHLEN) return fail(v[0], 36); memcpy(b, PB2, r + 1); } }
		memcpy(IO, base(PB), strlen(base(PB)) + 1); b = (char *)base(PB); if (b != PB) { *b = 0; if ((r = sys(NR_chdir, PB)) < 0) return fail(v[0], r); }
		sys(NR_getcwd, PB2, PATHLEN); pf("%s%s%s\n", PB2, PB2[1] ? "/" : "", IO); return 0;
	}
	if ((r = sys(NR_readlink, v[0], PB, PATHLEN - 1)) < 0) return 1;
	PB[r] = 0; pf("%s\n", PB); return 0;
}
