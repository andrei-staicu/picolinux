/* folder: files of another computer in a directory of this one. The kernel (../kernel/folder.c) asks, this program asks the other computer, over
 * SSH with its file transfer part, SFTP version 3, which every sshd has: macOS, Linux, Windows with OpenSSH. Included by tls.c, after sshc.c.
 *
 *	folder ana@mac.local:Documents /root/mac	tries the connection, mounts, and starts the program that stays: folder -r FD TRIES HOST ..
 *
 * That one connects when somebody looks into the directory. When the connection is lost, it starts itself again in the same place
 * (sdie() in sshc.c), and the kernel repeats the question that was not answered. */
#include "../kernel/folder.h"
enum { F_OPEN = 3, F_CLOSE, F_READ, F_WRITE, F_SETSTAT = 9, F_OPENDIR = 11, F_READDIR, F_REMOVE, F_MKDIR, F_RMDIR, F_REALPATH, F_STAT, F_RENAME, F_STATUS = 101, F_HANDLE, F_DATA, F_NAME, F_ATTRS, F_EXT = 200 };
#define AHEAD 8192u			/* so much at a time when a file is read from one end to the other */
#define NAMES 65536u			/* as much as the names of one directory may take; the memory for them grows */
struct fold {
	int dev; u32 peer, theirs, max, win, id, posix, left, on; u8 *in; u32 inn;	/* left: of the message that is being read; in, inn: of the packet */
	struct folder_msg q; u8 rest[FOLDER_MSG - sizeof(struct folder_msg) + 4096];		/* the question */
	u8 a[FOLDER_PATH + 4096];	/* the answer */
	u8 o[1900]; u32 on_; const u8 *x; u32 xn;	/* a message to the other side, and data that belongs behind it */
	char base[512];
	struct { u8 h[256]; u32 n; char path[512]; } f[2];	/* open there: for reading, for writing */
	u8 *ahead; u32 an, used; s64 aat, next;	/* what was read, and from where; where the next look would go on */
	char listed[512]; char *names; u32 nn, room;
};
_Static_assert(sizeof(struct fold) <= 16384, "four pages in one piece; larger ones are hard to find");
static struct fold *F;
static void fout(void)	/* sends the message in o */
{
	u32 at = 0, k, all = F->on_ + F->xn; int t; put32(F->o, all - 4);
	while (at < all) {
		while (!F->theirs) { if ((t = srecv(1)) == S_WINDOW) g32(), F->theirs += g32(); else if (t == S_KEXINIT) kex(1, 1); else if (t != S_REQ) sdie("unexpected message"); }
		k = at < F->on_ ? F->on_ - at : all - at; if (k > F->theirs) k = F->theirs; if (k > F->max) k = F->max;
		sbegin(S_DATA); s32(F->peer); sstr(at < F->on_ ? F->o + at : F->x + at - F->on_, k); ssend(); at += k; F->theirs -= k;
	}
	F->xn = 0;
}
static void f8(u32 v) { if (F->on_ < sizeof F->o) F->o[F->on_++] = v; }
static void f32(u32 v) { f8(v >> 24); f8(v >> 16); f8(v >> 8); f8(v); }
static void fstr(const void *d, u32 n) { f32(n); if (F->on_ + n > sizeof F->o) n = 0; memcpy(F->o + F->on_, d, n); F->on_ += n; }
static void fpath(const char *p)	/* /x in the directory is base/x there */
{ u32 b = strlen(F->base), n = strlen(p); if (n == 1) n = 0; if (b == 1 && n) b = 0; f32(b + n); memcpy(F->o + F->on_, F->base, b); memcpy(F->o + F->on_ + b, p, n); F->on_ += b + n; }
static void fbegin(int t) { F->on_ = 4; f8(t); f32(++F->id); }
static u32 fin(u8 *d, u32 n)	/* n bytes of what comes; d may be NULL */
{
	u32 k, all = n; while (n) {
		if (!F->inn) {
			int t = srecv(1);
			if (t == S_DATA) { g32(); F->in = gstr(&F->inn); F->win -= F->inn; if (F->win < SWIN / 2) { sbegin(S_WINDOW); s32(F->peer); s32(SWIN - F->win); ssend(); F->win = SWIN; } }
			else if (t == S_WINDOW) g32(), F->theirs += g32(); else if (t == S_KEXINIT) kex(1, 1); else if (t == S_CLOSE || t == S_EOF) sdie("the other computer has ended the connection");
			continue;
		}
		k = n < F->inn ? n : F->inn; if (d) memcpy(d, F->in, k), d += k; F->in += k; F->inn -= k; n -= k;
	}
	return all;
}
static u32 i32(void) { u8 b[4]; if (F->left < 4) sdie("bad answer"); F->left -= fin(b, 4); return be32(b); }
static u32 istr(void *d, u32 max)	/* a text; more than max - 1 bytes are left out */
{ u32 n = i32(), k = n < max ? n : max - 1; if (n > F->left) sdie("bad answer"); fin(d, k); ((u8 *)d)[k] = 0; fin(NULL, n - k); F->left -= n; return k; }
static void iend(void) { fin(NULL, F->left); F->left = 0; }
static int ask_(void)	/* sends, and gives the kind of the answer */
{ u8 h[9]; fout(); fin(h, 5); F->left = be32(h) - 1; if (F->left < 4 || F->left > 300000 || i32() != F->id) sdie("bad answer"); return h[4]; }
static int why(int t)	/* a STATUS as an error, 0 when it was ok; 1 at the end of a file */
{ static const u8 e[] = { 0, 0, 2, 13, 5, 71, 107, 107, 95 }; u32 s; if (t != F_STATUS) sdie("bad answer"); s = i32(); iend(); return s == 1 ? 1 : s < 9 ? -e[s] : -5; }
static void iattr(struct folder_attr *a)
{
	u32 f = i32(), n; a->size = 0; a->mode = 0100600; a->mtime = 0; if (f & 1) a->size = (s64)((u64)i32() << 32), a->size |= i32(); if (f & 2) i32(), i32();
	if (f & 4) a->mode = i32(); if (f & 8) i32(), a->mtime = i32(); if (f >> 31) for (n = i32(); n && n < 100; n--) { u8 x[2]; istr(x, 2); istr(x, 2); }
}
static int fattr(const char *p, struct folder_attr *a) { int t; fbegin(F_STAT); fpath(p); if ((t = ask_()) != F_ATTRS) return (t = why(t)) == 1 ? -5 : t ? t : -5; iattr(a); iend(); return 0; }
static void shut(int i) { if (F->f[i].n) { fbegin(F_CLOSE); fstr(F->f[i].h, F->f[i].n); F->f[i].n = 0; why(ask_()); } }
static void forget(void) { shut(0); shut(1); F->an = 0; F->next = -1; F->listed[0] = 0; }
static int fopen_(int w, const char *p, u32 flags, u32 mode)
{
	int t; if (F->f[w].n && !strcmp(F->f[w].path, p)) return 0; shut(w); fbegin(F_OPEN); fpath(p); f32(flags); if (mode) f32(4), f32(mode); else f32(0);
	if ((t = ask_()) != F_HANDLE) return (t = why(t)) ? t : -5; F->f[w].n = istr(F->f[w].h, sizeof F->f[w].h); iend(); memcpy(F->f[w].path, p, strlen(p) + 1); return 0;
}
static int chunk(s64 off, u32 want, u8 *d)	/* what one READ gives */
{ int t; u32 n; fbegin(F_READ); fstr(F->f[0].h, F->f[0].n); f32((u64)off >> 32); f32(off); f32(want); if ((t = ask_()) != F_DATA) return (t = why(t)) == 1 ? 0 : t ? t : -5; n = i32(); if (n > want || n > F->left) sdie("bad answer"); fin(d, n); F->left -= n; iend(); return n; }
static int fread_(const char *p, s64 off, u32 want, u8 *d)
{
	int r; u32 n, done = 0, size; if (!F->f[0].n || strcmp(F->f[0].path, p)) { F->an = 0; F->next = -1; if ((r = fopen_(0, p, 1, 0))) return r; }
	while (done < want) {
		if (off >= F->aat && off < F->aat + (s64)F->an) { n = F->aat + F->an - off; if (n > want - done) n = want - done; memcpy(d + done, F->ahead + (u32)(off - F->aat), n); done += n; off += n; continue; }
		size = off == F->next ? AHEAD : 4096; F->an = 0; if ((r = chunk(off, size, F->ahead)) < 0) return done ? (int)done : r; if (!r) break; F->aat = off; F->an = r; F->next = off + r;
	}
	return done;
}
static int flist(const char *p, u32 from, u8 *d)	/* names from that number on; all are read at once, when somebody asks for the first */
{
	int t; u32 i, n, k; u8 *c, h[256]; u32 hn; struct folder_attr a; char name[256], skip[2];
	if (!from || strcmp(F->listed, p)) {
		F->listed[0] = 0; F->nn = 0; fbegin(F_OPENDIR); fpath(p); if ((t = ask_()) != F_HANDLE) return (t = why(t)) ? t : -5; hn = istr(h, sizeof h); iend();
		for (k = 0;;) {
			fbegin(F_READDIR); fstr(h, hn); if ((t = ask_()) != F_NAME) { t = why(t); break; }
			for (n = i32(); n; n--) { i = istr(name, sizeof name); istr(skip, 2); iattr(&a); if (i > FOLDER_NAME || !strcmp(name, ".") || !strcmp(name, "..") || strchr(name, '/')) continue;
				if (F->nn + i + 2 > F->room) { u32 r = F->room ? F->room * 2 : 4096; long x = r > NAMES ? -12 : sys(NR_mmap2, 0, r, 3, 0x22, -1, 0); if (BADPTR(x)) { k = 1; continue; } if (F->nn) memcpy((char *)x, F->names, F->nn); if (F->room) sys(NR_munmap, F->names, F->room); F->names = (char *)x; F->room = r; }
				F->names[F->nn++] = (a.mode & 0170000) == 0040000 ? 'd' : '-'; F->names[F->nn++] = i; memcpy(F->names + F->nn, name, i); F->nn += i; }
			iend();
		}
		fbegin(F_CLOSE); fstr(h, hn); why(ask_()); if (t != 1) return t ? t : -5; if (k) return -75; memcpy(F->listed, p, strlen(p) + 1);
	}
	for (c = (u8 *)F->names, i = 0; i < from && c < (u8 *)F->names + F->nn; i++) c += 2 + c[1];
	for (n = 0; c < (u8 *)F->names + F->nn && n + 2 + c[1] <= 4096; c += k) k = 2 + c[1], memcpy(d + n, c, k), n += k;
	return n;
}
static int does_(u8 *d)	/* the question in q: what comes of it; d is for the answer, 4096 bytes */
{
	struct folder_msg *q = &F->q; const char *p = (char *)q + FOLDER_PATH, *p2 = (char *)q + FOLDER_PATH2; int r, t, op = q->op;
	switch (op) {
	case FOLDER_ATTR: return (r = fattr(p, (struct folder_attr *)d)) ? r : (int)sizeof(struct folder_attr);
	case FOLDER_LIST: return flist(p, (u32)q->off, d);
	case FOLDER_READ: return fread_(p, q->off, q->len > 4096 ? 4096 : q->len, d);
	case FOLDER_WRITE: {
		if (F->f[0].n && !strcmp(F->f[0].path, p)) shut(0), F->an = 0; if ((r = fopen_(1, p, 2, 0))) return r;
		fbegin(F_WRITE); fstr(F->f[1].h, F->f[1].n); f32((u64)q->off >> 32); f32(q->off); f32(q->len); F->x = (u8 *)q + FOLDER_MSG; F->xn = q->len; return why(ask_());
	}
	}
	forget();
	switch (op) {
	case FOLDER_CREATE: r = fopen_(1, p, 2 | 8, q->mode); break;
	case FOLDER_MKDIR: fbegin(F_MKDIR); fpath(p); f32(4); f32(q->mode); r = why(ask_()); if (r == -5) r = -17; break;
	case FOLDER_UNLINK: fbegin(F_REMOVE); fpath(p); return why(ask_());
	case FOLDER_RMDIR: fbegin(F_RMDIR); fpath(p); r = why(ask_()); return r == -5 ? -39 : r;
	case FOLDER_RENAME:
		if (F->posix) { fbegin(F_EXT); fstr("posix-rename@openssh.com", 24); } else { struct folder_attr a; if (!fattr(p2, &a)) { fbegin(F_REMOVE); fpath(p2); why(ask_()); } fbegin(F_RENAME); }
		fpath(p); fpath(p2); return why(ask_());
	case FOLDER_SIZE: case FOLDER_MODE: case FOLDER_TIME:
		t = op == FOLDER_SIZE ? 1 : op == FOLDER_MODE ? 4 : 8; fbegin(F_SETSTAT); fpath(p); f32(t); if (t == 4) f32(q->mode); else f32(t == 1 ? (u32)((u64)q->off >> 32) : (u32)q->off), f32(q->off); r = why(ask_()); break;
	default: return -38;
	}
	return r ? r : (r = fattr(p, (struct folder_attr *)d)) ? r : (int)sizeof(struct folder_attr);
}
static void reach(const char *host, const char *port, const char *key, int yes)	/* connects, and begins with SFTP */
{
	static const char sub[] = "subsystem"; u32 n; u8 h[5]; char x[64]; int t; char *who = scratch + 1400; n = strlen(host); if (n > 120) n = 120; memcpy(who, host, n); who[n] = 0;
	sopen(who, port, NULL, key, yes, 1); F->win = SWIN;
	sbegin(S_OPEN); stext("session"); s32(0); s32(SWIN); s32(2048); ssend(); if (srecv(1) != S_OPENED) sdie("it opens no session"); g32(); F->peer = g32(); F->theirs = g32(); F->max = g32(); if (F->max > 1400) F->max = 1400;
	sbegin(S_REQ); s32(F->peer); stext(sub); s8(1); stext("sftp"); ssend(); while ((t = srecv(1)) == S_WINDOW) g32(), F->theirs += g32(); if (t != S_ROK) sdie("it has no SFTP");
	F->on_ = 4; f8(1); f32(3); fout(); fin(h, 5); F->left = be32(h) - 1; if (h[4] != 2) sdie("it has no SFTP"); i32(); while (F->left) { istr(x, sizeof x); if (!strcmp(x, "posix-rename@openssh.com")) F->posix = 1; istr(x, sizeof x); }
}
static long question_(void) { long r = sys(NR_read, F->dev, &F->q, FOLDER_MSG + 4096); return r; }
static void tell_(int r, u32 n) { struct folder_msg *a = (struct folder_msg *)F->a; a->seq = F->q.seq; a->ret = r; sys(NR_write, F->dev, a, FOLDER_PATH + n); }
static int stays(char **v)	/* -r FD TRIES HOST PORT KEY BASE: the program behind the directory */
{
	static const char digit[] = "0123456789"; u32 tries = num(v[2], NULL), n = strlen(v[6]); struct { int fd; short ev, re; } p; char again[2] = { 0, 0 }; char *w[] = { "folder", "-r", v[1], again, v[3], v[4], v[5], v[6], NULL }; int r, idle; long x;
	F->dev = num(v[1], NULL); if (n >= sizeof F->base) return 1; memcpy(F->base, v[6], n + 1); F->next = -1;
	for (;;) {	/* a question first, then the connection */
		if (question_() <= 0) return 0; if (tries < 3) break;
		tell_(-113, 0); tries = 0;	/* three times nothing: whoever asked learns it */
	}
	nap(tries * 700); again[0] = digit[tries + 1]; co->again = w; reach(v[3], v[4], v[5][0] ? v[5] : NULL, 0); again[0] = '0';
	for (idle = 0;; ) {
		r = does_(F->a + FOLDER_PATH); { int op = F->q.op; tell_(r, r > 0 && op != FOLDER_WRITE ? r : 0); }
		p.fd = F->dev; p.ev = 1;
		for (idle = 0; (x = sys(NR_poll, &p, 1, 2000)) == 0; idle++) { if (!idle) forget(); if (idle == 30) { sbegin(S_DISC); s32(11); stext("bye"); stext(""); ssend(); sys(NR_execve, "/bin/folder", w, environ); return 1; } }	/* a minute: the connection ends, and begins when it is needed */
		if (x < 0 || question_() <= 0) { forget(); sbegin(S_DISC); s32(11); stext("bye"); stext(""); ssend(); return 0; }	/* umount */
	}
}
int folder_main(int c, char **v)
{
	const char *a[3] = { NULL, NULL, NULL }, *port, *dir; char *h, *path, opt[16] = "fd=", *w[9], fdt[2] = { 0, 0 }; u32 f, n; int i, t, dev, pid; long r; struct folder_attr at; struct stat64 st; char **all = v; u32 sa[5] = { 1 };
	if (c == 1) { char *b, *p, *e; t = sys(NR_open, "/proc/mounts", 0, 0); b = readall(t, &n, NULL); for (p = b; p && *p; p = e) { for (e = p; *e && *e != '\n'; e++) ; if (*e) *e++ = 0; if (strstr(p, " folder ")) { char *q = strchr(p, ' '), *z = strchr(q + 1, ' '); *q = *z = 0; pf("%-24s %s\n", q + 1, p); } } return 0; }
	if (!strcmp(v[1], "off") && c == 3) return (r = sys(NR_umount2, v[2], 0)) < 0 ? fail(v[2], r) : 0;
	r = sys(NR_mmap2, 0, sizeof *co, 3, 0x22, -1, 0); if (BADPTR(r)) return fail(me, 12); co = (struct sshc *)r; co->tty = -1;
	r = sys(NR_mmap2, 0, sizeof *F, 3, 0x22, -1, 0); if (BADPTR(r)) return fail(me, 12); F = (struct fold *)r;
	r = sys(NR_mmap2, 0, AHEAD, 3, 0x22, -1, 0); if (BADPTR(r)) return fail(me, 12); F->ahead = (u8 *)r;
	if (c == 8 && !strcmp(v[1], "-r")) return stays(all + 1);
	f = opts(&c, &v, "p:i:y", a); if (c != 2 || !(path = strchr(v[0], ':'))) return usage(); h = v[0]; *path++ = 0; dir = v[1]; port = a[0] ? a[0] : "22"; if (!*h || strlen(h) > 110 || strlen(path) > 400) return usage();
	if ((dev = sys(NR_open, "/dev/folder", 2, 0)) < 0) return fail("/dev/folder", dev); if (dev > 9) return 1;
	if (!a[1] && sys(NR_stat64, "/root/.ssh/id_ed25519", &st) < 0) return bad("there is no key yet. Once: ssh-keygen, then ssh-copy-id USER@HOST");
	F->dev = dev; reach(h, port, a[1], !!(f & 4));
	fbegin(F_REALPATH); fstr(*path ? path : ".", *path ? strlen(path) : 1); if ((t = ask_()) != F_NAME) { r = why(t); return fail(path, r < 0 ? r : 2); } i32(); istr(F->base, sizeof F->base - 1); iend();
	if ((t = fattr("/", &at))) return fail(F->base, t); if ((at.mode & 0170000) != 0040000) return fail(F->base, 20);
	sbegin(S_DISC); s32(11); stext("bye"); stext(""); ssend(); sys(NR_close, co->fd);
	sys(NR_mkdir, dir, 0755); opt[3] = '0' + dev; opt[4] = 0; h[strlen(h)] = ':'; if ((r = sys(NR_mount, v[0], dir, "folder", 0, opt)) < 0) return fail(dir, r); *--path = 0;
	fdt[0] = '0' + dev; w[0] = "folder"; w[1] = "-r"; w[2] = fdt; w[3] = "0"; w[4] = h; w[5] = (char *)port; w[6] = a[1] ? (char *)a[1] : ""; w[7] = F->base; w[8] = NULL;
	pf("%s is in %s\n", F->base, dir); flush();
	if (!(pid = vfork())) { sys(NR_sigaction, 1, sa, 0, 8); sys(NR_setsid); i = sys(NR_open, "/dev/null", 2, 0); sys(NR_dup2, i, 0); sys(NR_dup2, i, 1); sys(NR_dup2, i, 2); if (i > 2) sys(NR_close, i); sys(NR_execve, "/bin/folder", w, environ); sys(NR_exit, 127); }
	return pid < 0 ? fail(me, pid) : 0;
}
