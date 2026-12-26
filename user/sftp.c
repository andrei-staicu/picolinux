/* The far end of `sftp`, `scp` and file managers: version 3 of the protocol, on standard input and output.
 * Nothing is kept in memory but one page each way: what is written goes to the file as it comes in. */
#include "pico.h"
enum { F_INIT = 1, F_VERSION, F_OPEN, F_CLOSE, F_READ, F_WRITE, F_LSTAT, F_FSTAT, F_SETSTAT, F_FSETSTAT, F_OPENDIR, F_READDIR, F_REMOVE, F_MKDIR,
	F_RMDIR, F_REALPATH, F_STAT, F_RENAME, F_READLINK, F_SYMLINK, F_STATUS = 101, F_HANDLE, F_DATA, F_NAME, F_ATTRS, F_EXTENDED = 200, F_REPLY };
#define PATHS 256
#define NFD 16
#define in_ ((u8 *)scratch + 1408)	/* 512 bytes from the client */
struct sftp { u32 at, got, left, on, id; u8 *o, *w; };	/* left: of the message; o: the answer; w: data for a file */
struct attr { u32 flags, size, mode, at, mt; };
static u32 eat(struct sftp *s, void *to, u32 n)	/* up to n bytes of the message, 0 at its end */
{
	u32 k; if (n > s->left) n = s->left;
	if (!n) return 0;
	if (s->at == s->got) { long r = sys(NR_read, 0, in_, 512); if (r <= 0) sys(NR_exit, 0); s->got = r; s->at = 0; }
	k = s->got - s->at; if (k > n) k = n;
	if (to) memcpy(to, in_ + s->at, k);
	s->at += k; s->left -= k; return k;
}
static u32 g32(struct sftp *s) { u8 b[4] = { 0 }; u32 i, k; for (i = 0; i < 4 && (k = eat(s, b + i, 4 - i)); i += k) ; return b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
static u32 text(struct sftp *s, char *to, u32 max)	/* a string; one that is too long becomes empty, which no call accepts */
{
	u32 n = g32(s), i, k; int ok = n < max && n <= s->left;
	for (i = 0; i < n && (k = eat(s, ok ? to + i : NULL, n - i)); i += k) ;
	to[ok ? n : 0] = 0; return ok ? n : 0;
}
static void o32(struct sftp *s, u32 v) { u8 *p = s->o + s->on; p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; s->on += 4; }
static void ostr(struct sftp *s, const char *t) { u32 n = strlen(t); o32(s, n); memcpy(s->o + s->on, t, n); s->on += n; }
static void start(struct sftp *s, int type) { s->on = 4; s->o[s->on++] = type; if (type != F_VERSION) o32(s, s->id); }
static void done(struct sftp *s)
{
	u32 n = s->on, i; long r; s->on = 0; o32(s, n - 4);
	for (i = 0; i < n; i += r) if ((r = sys(NR_write, 1, s->o + i, n - i)) <= 0) sys(NR_exit, 1);
}
static void answer(struct sftp *s, long e)	/* the outcome of a call; 1: the end of a file */
{
	start(s, F_STATUS); o32(s, e >= 0 ? e : e == -2 ? 2 : e == -13 || e == -1 || e == -30 ? 3 : e == -38 ? 8 : 4);
	ostr(s, e >= 0 ? "" : e == -2 ? "No such file or directory" : e == -28 ? "No space left on device" : e == -30 ? "Read-only file system: use /root or /tmp" : e == -17 ? "File exists" : e == -39 ? "Directory not empty" : e == -21 ? "Is a directory" : e == -38 ? "Not supported" : "Failure");
	ostr(s, ""); done(s);
}
static void oattr(struct sftp *s, const struct stat64 *t) { o32(s, 15); o32(s, 0); o32(s, t->size); o32(s, 0); o32(s, 0); o32(s, t->mode); o32(s, t->at); o32(s, t->mt); }
static void gattr(struct sftp *s, struct attr *a)
{
	a->flags = g32(s);
	if (a->flags & 1) g32(s), a->size = g32(s);
	if (a->flags & 2) g32(s), g32(s);
	if (a->flags & 4) a->mode = g32(s) & 07777;
	if (a->flags & 8) a->at = g32(s), a->mt = g32(s);
}
static long change(const char *path, int fd, struct attr *a)	/* by name or by descriptor */
{
	long r = 0; struct ts t[2] = { { a->at, 0 }, { a->mt, 0 } };
	if (a->flags & 1) r = path ? sys(193, path, 0, a->size, 0) : sys(194, fd, 0, a->size, 0);
	if (a->flags & 4 && r >= 0) r = path ? sys(NR_chmod, path, a->mode) : sys(94, fd, a->mode);
	if (a->flags & 8 && r >= 0) r = sys(NR_utimensat, path ? -100 : fd, path, t, 0);
	return r < 0 ? r : 0;
}
static void clean(char *p, char *tmp)	/* an absolute path without . and .. */
{
	u32 n = 0; char *q;
	if (*p != '/') { long r = sys(NR_getcwd, tmp, PATHS); n = r > 1 ? strlen(tmp) : 0; }
	for (q = p; *q; ) {
		u32 k; while (*q == '/') q++;
		for (k = 0; q[k] && q[k] != '/'; k++) ;
		if (k == 2 && q[0] == '.' && q[1] == '.') while (n && tmp[--n] != '/') ;
		else if (k && !(k == 1 && *q == '.') && n + k + 2 < PATHS) tmp[n++] = '/', memcpy(tmp + n, q, k), n += k;
		q += k;
	}
	if (!n) tmp[n++] = '/';
	tmp[n] = 0; memcpy(p, tmp, n + 1);
}
static void longname(struct sftp *s, const char *name, const struct stat64 *t, struct when *w)	/* what `ls -l` in sftp shows */
{
	char b[NAMELEN + 64], *p = b, d[12]; u32 v = t->size, k = 12, i, day[4] = { w->d, w->h, w->mi, 0 };
	*p++ = ISDIR(t->mode) ? 'd' : ISLNK(t->mode) ? 'l' : ISCHR(t->mode) ? 'c' : '-';
	for (i = 0; i < 9; i++) *p++ = t->mode & (256 >> i) ? "rwx"[i % 3] : '-';
	memcpy(p, "    1 root     root     ", 24); p += 24;
	do d[--k] = '0' + v % 10; while (v /= 10); for (i = 12 - k; i < 8; i++) *p++ = ' ';
	memcpy(p, d + k, 12 - k); p += 12 - k; *p++ = ' '; memcpy(p, "JanFebMarAprMayJunJulAugSepOctNovDec" + 3 * (w->mo - 1), 3); p += 3;
	for (i = 0; i < 3; i++) *p++ = i == 2 ? ':' : ' ', *p++ = '0' + day[i] / 10, *p++ = '0' + day[i] % 10;
	*p++ = ' '; memcpy(p, name, strlen(name) + 1); ostr(s, b);
}
static void readdir(struct sftp *s, int fd)
{
	char *const d = (char *)s->w, *path = d + 1024, rb[80]; const char *rule = tzrule(rb); u32 n = 0, l, at; long r = sys(NR_getdents64, fd, d, 512), o; struct stat64 st; struct when w;
	if (r <= 0) { answer(s, r ? r : 1); return; }
	start(s, F_NAME); at = s->on; o32(s, 0); memcpy(d + 512, "/proc/self/fd/", 14); d[526] = '0' + fd / 10; d[527] = '0' + fd % 10; d[528] = 0;
	if (fd < 10) d[526] = d[527], d[527] = 0;
	l = (o = sys(NR_readlink, d + 512, path, PATHS)) > 0 ? o : 0; if (l && path[l - 1] != '/') path[l++] = '/';
	for (o = 0; o < r; ) {
		struct dirent64 *e = (void *)(d + o); o += e->reclen; if (strlen(e->name) >= NAMELEN) continue;
		memcpy(path + l, e->name, strlen(e->name) + 1); if (sys(NR_lstat64, path, &st) < 0) memset(&st, 0, sizeof st);
		when(st.mt, rule, &w); ostr(s, e->name); longname(s, e->name, &st, &w); oattr(s, &st); n++;
	}
	r = s->on; s->on = at; o32(s, n); s->on = r; done(s);
}
static void named(struct sftp *s, const char *n) { struct stat64 none; memset(&none, 0, sizeof none); start(s, F_NAME); o32(s, 1); ostr(s, n); ostr(s, n); oattr(s, &none); done(s); }
static void body(struct sftp *s, int fd, u32 off)	/* data for a file: whole pages, which is how flash likes it */
{
	u32 n = g32(s), k, i, want; long r = 0;
	while (n && s->left) {
		want = 4096 - off % 4096; if (want > n) want = n;
		for (i = 0; i < want && (k = eat(s, s->w + i, want - i)); i += k) ;
		if (r >= 0 && (r = sys(181, fd, s->w, i, 0, off, 0)) >= 0 && (u32)r < i) r = -28;
		off += i; n -= i;
	}
	answer(s, r < 0 ? r : 0);
}
int sftp_main(int c, char **v)
{
	struct sftp S = { 0 }, *s = &S; char *const a = scratch, *const b = scratch + PATHS; struct attr t; struct stat64 st; int type, fd; long r; (void)c; (void)v;
	if ((r = sys(NR_mmap2, 0, 8192, 3, 0x22, -1, 0), BADPTR(r))) return fail("sftp", 12);
	s->o = (u8 *)r; s->w = s->o + 4096;
	for (;;) {
		s->left = 4; if (!(s->left = g32(s))) return 1;
		{ u8 x = 0; eat(s, &x, 1); type = x; }
		if (type == F_INIT) { start(s, F_VERSION); o32(s, 3); ostr(s, "posix-rename@openssh.com"); ostr(s, "1"); ostr(s, "limits@openssh.com"); ostr(s, "1"); ostr(s, "statvfs@openssh.com"); ostr(s, "2"); ostr(s, "hardlink@openssh.com"); ostr(s, "1"); done(s); while (eat(s, NULL, 512)) ; continue; }
		s->id = g32(s); fd = -1;
		if (type == F_CLOSE || type == F_READ || type == F_WRITE || type == F_FSTAT || type == F_FSETSTAT || type == F_READDIR) {	/* a handle is the descriptor itself */
			if (g32(s) == 4) fd = g32(s);
			if (fd < 3 || fd >= NFD) { while (eat(s, NULL, 512)) ; answer(s, -9); continue; }
		} else text(s, a, PATHS);
		switch (type) {
		case F_OPEN: { u32 f = g32(s); gattr(s, &t); fd = sys(NR_open, a, (f & 2 ? f & 1 ? 2 : 1 : 0) | (f & 4 ? 02000 : 0) | (f & 8 ? 0100 : 0) | (f & 16 ? 01000 : 0) | (f & 32 ? 0200 : 0), t.flags & 4 ? t.mode : 0644);
			if (fd >= NFD) sys(NR_close, fd), fd = -24;
			if (fd >= 0) { r = sys(197, fd, &st); if (ISDIR(st.mode)) sys(NR_close, fd), fd = -21; }
			if (fd < 0) answer(s, fd); else start(s, F_HANDLE), o32(s, 4), o32(s, fd), done(s);
			break; }
		case F_OPENDIR: fd = sys(NR_open, a, 040000, 0); if (fd >= NFD) sys(NR_close, fd), fd = -24; if (fd < 0) { answer(s, fd); break; } start(s, F_HANDLE); o32(s, 4); o32(s, fd); done(s); break;
		case F_CLOSE: answer(s, sys(NR_close, fd)); break;
		case F_READ: { u32 off; g32(s); off = g32(s); c = g32(s); if (c > 4000 || c < 0) c = 4000; r = sys(180, fd, s->o + 13, c, 0, off, 0); if (r <= 0) { answer(s, r ? r : 1); break; } start(s, F_DATA); o32(s, r); s->on += r; done(s); break; }
		case F_WRITE: { u32 off; g32(s); off = g32(s); body(s, fd, off); break; }
		case F_STAT: case F_LSTAT: case F_FSTAT:
			r = type == F_FSTAT ? sys(197, fd, &st) : sys(type == F_STAT ? NR_stat64 : NR_lstat64, a, &st);
			if (r < 0) { answer(s, r); break; }
			start(s, F_ATTRS); oattr(s, &st); done(s); break;
		case F_SETSTAT: gattr(s, &t); answer(s, change(a, 0, &t)); break;
		case F_FSETSTAT: gattr(s, &t); answer(s, change(NULL, fd, &t)); break;
		case F_READDIR: readdir(s, fd); break;
		case F_REMOVE: answer(s, sys(NR_unlink, a)); break;
		case F_MKDIR: gattr(s, &t); answer(s, sys(NR_mkdir, a, t.flags & 4 ? t.mode : 0755)); break;
		case F_RMDIR: answer(s, sys(NR_rmdir, a)); break;
		case F_REALPATH: clean(a, b); named(s, a); break;
		case F_RENAME: text(s, b, PATHS); answer(s, sys(NR_lstat64, b, &st) >= 0 ? -17 : sys(NR_rename, a, b)); break;
		case F_READLINK: r = sys(NR_readlink, a, b, PATHS - 1); if (r < 0) { answer(s, r); break; } b[r] = 0; named(s, b); break;
		case F_SYMLINK: text(s, b, PATHS); answer(s, sys(NR_symlink, a, b)); break;	/* OpenSSH sends the target first */
		case F_EXTENDED: /* a is its name */
			if (!strcmp(a, "posix-rename@openssh.com")) { text(s, a, PATHS); text(s, b, PATHS); answer(s, sys(NR_rename, a, b)); break; }
			if (!strcmp(a, "hardlink@openssh.com")) { text(s, a, PATHS); text(s, b, PATHS); answer(s, sys(NR_link, a, b)); break; }
			if (!strcmp(a, "limits@openssh.com")) { static const u16 l[] = { 34000, 4000, 32768, NFD - 3 }; start(s, F_REPLY); for (r = 0; r < 4; r++) o32(s, 0), o32(s, l[r]); done(s); break; }
			if (!strcmp(a, "statvfs@openssh.com")) {
				struct { u32 type, bs; u64 blocks, bfree, bavail, files, ffree; u32 f[2], nl, frs, fl, sp[4]; } f; u32 x[11]; text(s, a, PATHS);
				if ((r = sys(NR_statfs64, a, 88, &f)) < 0) { answer(s, r); break; }
				x[0] = x[1] = f.bs; x[2] = f.blocks; x[3] = f.bfree; x[4] = f.bavail; x[5] = f.files; x[6] = x[7] = f.ffree; x[8] = x[9] = 0; x[10] = 255;
				start(s, F_REPLY); for (r = 0; r < 11; r++) o32(s, 0), o32(s, x[r]); done(s); break;
			}	/* fallthrough */
		default: answer(s, -38);
		}
		while (eat(s, NULL, 512)) ;	/* what an unknown message had more */
	}
}
