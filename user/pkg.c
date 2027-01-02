/* pkg: programs from a repository. Its list is signed (Ed25519) and has the SHA-256 of every package, so it does
 * not matter who carries them. A package is a .tgz whose first file, .pkg, says what it is; the rest goes to
 * /usr/local. It is unpacked next door and then renamed into place, and a note tells how far that has come:
 * whatever the moment the power goes, the next pkg finishes the job or forgets it.
 *
 *	/data/pkg/index		the list, checked		/data/pkg/db/NAME	version, needs, text, then its files
 *	/data/pkg/new/		a package being put in		/data/pkg/move		its name, while files are renamed
 *	/data/pkg/drop		the name of one that is being removed
 */
#include "pico.h"
#include "../boot/crypto/monocypher-ed25519.h"
void sha256(u32 *h, const u8 *p); extern const u32 shak[];		/* text.c */
#define ROOT "/data/local/"
#define DIR "/data/pkg/"
#define PATHS 256
#define P1 scratch			/* paths: in /usr/local, in new/, and for the list of installed ones */
#define P2 (scratch + PATHS)
#define DB (scratch + 2 * PATHS)
#define URL (scratch + 3 * PATHS)	/* 320 */
#define L1 (scratch + 1088)		/* a line, 512 */
static char *idx; static int depth;	/* the list, in memory */
static char *cat3(char *b, const char *a, const char *c, const char *d) { u32 x = strlen(a), y = strlen(c), z = strlen(d); if (x + y + z >= PATHS) b[0] = 0; else memcpy(b, a, x), memcpy(b + x, c, y), memcpy(b + x + y, d, z + 1); return b; }
static int there(const char *p) { struct stat64 st; return sys(NR_lstat64, p, &st) >= 0; }
static int say2(const char *a, const char *b) { flush(); ofd = 2; pf("%s: %s: %s\n", me, a, b); flush(); ofd = 1; return 1; }
static int good(const char *n)	/* a name for a package */
{ const char *p = n; for (; *p; p++) if (!((*p | 32) >= 'a' && (*p | 32) <= 'z') && !(*p >= '0' && *p <= '9') && !((*p == '-' || *p == '+' || *p == '_' || *p == '.') && p > n)) return 0; return p > n && p - n < 32; }
static char *line(char *p) { while (*p && *p != '\n') p++; if (*p) *p++ = 0; return p; }	/* ends one; the next */
static u32 word(const char **p, const char **w) { const char *q = *p; u32 n = 0; while (*q == ' ' || *q == ',') q++; *w = q; while (q[n] && q[n] != ' ' && q[n] != ',' && q[n] != '\n') n++; *p = q + n; return n; }
static int newer(const char *a, const char *b)	/* is version a later than b? 1.10 is later than 1.9 */
{
	while (*a || *b) {
		u32 x = num(a, &a), y = num(b, &b); if (x != y) return x > y;
		while (*a && *a == *b && !(*a >= '0' && *a <= '9')) a++, b++;
		if ((*a >= '0' && *a <= '9') && (*b >= '0' && *b <= '9')) continue;
		if (*a != *b) return (u8)*a > (u8)*b;
	}
	return 0;
}
/* /etc/pkg.conf: "repo ADDRESS" and "key 64HEXDIGITS" */
static int says(const char *file, const char *k, char *to, u32 max)
{
	char *p = L1, *q; u32 n = strlen(k); if (load(file, L1, 512) <= 0) return 0;
	for (; *p; p = q) { q = line(p); if (!strncmp(p, k, n) && p[n] == ' ') { for (p += n; *p == ' '; p++) ; for (n = strlen(p); n && p[n - 1] <= ' '; n--) ; if (!n || n >= max) return 0; memcpy(to, p, n); to[n] = 0; return 1; } }
	return 0;
}
static int setting(const char *k, char *to, u32 max) { return says("/etc/pkg.conf", k, to, max); }
static int source(const char *k, char *to, u32 max)	/* where packages come from: what /etc says, both address and key, or else the repository of PicoLinux */
{ return says(setting("repo", to, max) ? "/etc/pkg.conf" : "/usr/share/pkg.conf", k, to, max); }
static int unhex(u8 *o, const char *s, int n)
{ for (; n--; o++) { int i; for (*o = i = 0; i < 2; i++, s++) { int c = *s | 32; if (c >= '0' && c <= '9') *o = *o << 4 | (c - '0'); else if (c >= 'a' && c <= 'f') *o = *o << 4 | (c - 'a' + 10); else return -1; } } return 0; }
static char *whole(const char *f) { u32 n; char *b; int fd = sys(NR_open, f, 0, 0); if (fd < 0) return NULL; b = readall(fd, &n, NULL); sys(NR_close, fd); return b; }
static int call(const char *a, ...)	/* runs a command; a table of its words would live in RAM */
{ const char *w[8] = { a }; int i = 0; va_list l; va_start(l, a); while (w[i] && i < 7) w[++i] = va_arg(l, const char *); va_end(l); return run((char **)w); }
static void quit(const char *m) { bad(m); sys(NR_exit, 1); }
/* ---- the files of a package ---- */
static int each(char *sub, int (*f)(const char *sub, void *), void *arg)	/* f for every file below /data/pkg/new */
{
	char name[NAMELEN] = ""; u32 n = strlen(sub), l; int r = 0; struct stat64 st; if (n > 150) return say2(sub, "too deep");
	while (!r && nextname(cat3(P2, DIR "new/", sub, ""), ALL, name, name) > 0) {
		l = strlen(name); if (!n && !strcmp(name, ".pkg")) continue;
		memcpy(sub + n, name, l + 1); cat3(P2, DIR "new/", sub, ""); if (sys(NR_lstat64, P2, &st) < 0) continue;
		if (ISDIR(st.mode)) { sub[n + l] = '/'; sub[n + l + 1] = 0; r = each(sub, f, arg); } else r = f(sub, arg);
		sub[n] = 0;
	}
	return r;
}
static int owned(const char *db, const char *sub)	/* is it in this package's list? */
{ char *p, *q; int i, hit = 0; if (!db) return 0; for (i = 0, p = (char *)db; *p && !hit; i++, p = q) { for (q = p; *q && *q != '\n'; q++) ; hit = i > 2 && (u32)(q - p) == strlen(sub) && !strncmp(p, sub, q - p); if (*q) q++; } return hit; }
static int clash(const char *sub, void *old) { return there(cat3(P1, ROOT, sub, "")) && !owned(old, sub) ? say2(P1, "exists and belongs to somebody else (--force replaces it)") : 0; }
static int enlist(const char *sub, void *fd) { u32 n = strlen(sub); memcpy(L1, sub, n); L1[n] = '\n'; return sys(NR_write, *(int *)fd, L1, n + 1) != (long)n + 1 ? fail("/data", 28) : 0; }
static int place(const char *sub, void *x)
{ char *p; long r; (void)x; cat3(P1, ROOT, sub, ""); cat3(P2, DIR "new/", sub, ""); for (p = P1 + sizeof ROOT - 1; *p; p++) if (*p == '/') { *p = 0; sys(NR_mkdir, P1, 0755); *p = '/'; } if ((r = sys(NR_rename, P2, P1)) < 0) return fail(P1, r); return 0; }
static void drop(const char *sub)	/* a file of /usr/local, and the directories that are empty then; bin stays */
{ u32 n; sys(NR_unlink, cat3(P1, ROOT, sub, "")); for (n = strlen(P1); n > sizeof ROOT - 1; n--) if (P1[n] == '/') { P1[n] = 0; if (!strcmp(P1 + sizeof ROOT - 1, "bin") || sys(NR_rmdir, P1) < 0) break; } }
static void sweep(void) { call("rm", "-rf", DIR "new", DIR "new.tgz", DIR "db.new", NULL); }
/* The second half of an installation; it may be repeated. */
static int moves(const char *name)
{
	char sub[PATHS] = "", *old, *new_, *p, *q; int i, r;
	cat3(DB, DIR "db/", name, ""); if (there(DIR "db.new")) sys(NR_rename, DB, DIR "old"), sys(NR_rename, DIR "db.new", DB);
	if ((r = each(sub, place, NULL))) return r;
	cat3(DB, DIR "db/", name, ""); old = whole(DIR "old"); new_ = whole(DB);
	if (old && new_) for (i = 0, p = old; *p; i++, p = q) { q = line(p); if (i > 2 && !owned(new_, p)) drop(p); }
	sys(NR_unlink, DIR "old"); sys(NR_sync); sys(NR_unlink, DIR "move"); sweep(); return 0;
}
static int gone(const char *name)	/* the files of a package, then its entry; the note says that this has begun */
{
	char *b, *p, *q; int i; if ((b = whole(cat3(DB, DIR "db/", name, "")))) for (i = 0, p = b; *p; i++, p = q) { q = line(p); if (i > 2) drop(p); }
	sys(NR_unlink, cat3(DB, DIR "db/", name, "")); sys(NR_sync); sys(NR_unlink, DIR "drop"); return 0;
}
static void resume(void)
{
	char n[40]; long r = load(DIR "drop", n, 40); if (r > 0) pf("Finishing the removal of %s\n", n), flush(), gone(n);
	r = load(DIR "move", n, 40);
	if (r > 0) { pf("Finishing the installation of %s\n", n); flush(); moves(n); } else if (there(DIR "new") || there(DIR "new.tgz") || there(DIR "db.new")) sweep();
}
static const char *edition(void) { return there("/bin/desktop") ? "picolinux-desktop" : "picolinux"; }	/* under this name a repository offers the system itself */
static const char *version(const char *name, char *to)	/* of what is installed */
{ char *q; if (!strcmp(name, edition())) return memcpy(to, VERSION, sizeof VERSION); if (load(cat3(DB, DIR "db/", name, ""), to, 64) <= 0) return NULL; q = strchr(to, '\n'); if (q) *q = 0; return to; }
static int hashed_from(int fd, const char *want)	/* is this the SHA-256 of what follows? */
{
	u32 h[8], n = 0, len = 0, i; u8 b[64]; char *d = L1; long r; if (fd < 0) return 0;
	memcpy(h, shak + 64, 32);
	while ((r = sys(NR_read, fd, d, 512)) > 0) for (len += r, i = 0; i < (u32)r; i++) { b[n++] = d[i]; if (n == 64) sha256(h, b), n = 0; }
	sys(NR_close, fd); b[n++] = 0x80; if (n > 56) { memset(b + n, 0, 64 - n); sha256(h, b); n = 0; }
	memset(b + n, 0, 64 - n); for (i = 0; i < 4; i++) b[63 - i] = len << 3 >> 8 * i; b[59] = len >> 29; sha256(h, b);
	for (i = 0; i < 32; i++) { u8 x; if (unhex(&x, want + 2 * i, 1) || x != (u8)(h[i / 4] >> (24 - i % 4 * 8))) return 0; } return 1;
}
static int hashed(const char *f, const char *want) { return hashed_from(sys(NR_open, f, 0, 0), want); }
/* Lines of the list: NAME|VERSION|SIZE|SHA256|OLDEST SYSTEM|NEEDS|TEXT, and since 1.14 |KIND|HOW TO START IT|MORE ABOUT IT */
static char *entries(char *p, char **f, int k)	/* the first k fields of the next line, copied to L1; NULL at the end */
{
	int i; u32 n; for (;;) {
		char *q = p; if (!*p) return NULL; while (*q && *q != '\n') q++;
		n = q - p < 511 ? q - p : 511; memcpy(L1, p, n); L1[n] = 0; p = *q ? q + 1 : q; if (L1[0] == '#' || !strchr(L1, '|')) continue;
		for (i = 0, q = L1; i < k; i++) { f[i] = q; while (*q && *q != '|') q++; if (*q) *q++ = 0; }
		if (good(f[0])) return p;
	}
}
static char *entry(char *p, char **f) { return entries(p, f, 7); }
static void lists(void) { if (!idx && !(idx = whole(DIR "index"))) { struct stat64 is; quit(sys(NR_stat64, DIR "index", &is) < 0 ? "no list of packages yet: pkg update" : "not enough memory for the list of packages (see free); nothing is lost"); } }
static int unpack(const char *file, const char *name, int force);
#define ROOM 300			/* KB for a small update; a whole new version needs 1400 */
static u32 space(void)			/* KB that are free in /data */
{ struct { u32 type, bs; u64 blocks, bfree, bavail, files, ffree; u32 x[12]; } s; return sys(NR_statfs64, "/data", 88, &s) < 0 ? ~0u : (u32)s.bavail * (s.bs / 1024); }
static int install(const char *name, int force, int quiet)
{
	char v[64], *f[7], *p, *best = NULL, need[100]; const char *w, *q; u32 n; int found = 0; struct stat64 st;
	lists(); for (p = idx; (best = p, p = entry(p, f)); ) if (!strcmp(f[0], name)) { found = 1; break; }
	if (!found) return say2(name, "no such package; pkg search shows them all");
	if (version(name, v) && !newer(f[1], v)) { if (!quiet) pf("%s %s is already installed\n", name, v); return 0; }
	if (!strncmp(name, "picolinux", 9)) return bad("the system itself comes with: update");
	if (newer(f[4], VERSION)) { flush(); ofd = 2; pf("pkg: %s needs PicoLinux %s or later\n", name, f[4]); flush(); ofd = 1; return 1; }
	if (strlen(f[5]) > 99 || ++depth > 5) return say2(name, "it needs too many others");
	memcpy(need, f[5], strlen(f[5]) + 1);
	for (q = need; (n = word(&q, &w)); ) { char d[33]; if (n > 32) return 1; memcpy(d, w, n); d[n] = 0; if (install(d, force, 1)) return 1; }
	depth--; entry(best, f);
	if (space() < num(f[2], NULL) / 1024 * 3 + 40) return say2(name, "not enough space on /data");
	pf("%s %s: getting %u bytes\n", f[0], f[1], num(f[2], NULL)); flush();
	if (!source("repo", URL, 200)) return bad("no repository in /etc/pkg.conf");	/* uses L1 */
	entry(best, f); n = strlen(URL); if (n && URL[n - 1] == '/') n--; URL[n++] = '/'; if (n + strlen(f[0]) + strlen(f[1]) > 310) return 1;
	{ u32 l = strlen(f[0]); memcpy(URL + n, f[0], l); n += l; URL[n++] = '-'; l = strlen(f[1]); memcpy(URL + n, f[1], l); memcpy(URL + n + l, ".tgz", 5); }
	{ static const char to[] = DIR "new.tgz"; char sum[65]; memcpy(sum, f[3], 64); sum[64] = 0; n = num(f[2], NULL);
	  if (strlen(f[3]) != 64) return say2(name, "damaged list");
	  if (call("wget", "-q", "-O", to, URL, NULL)) return say2(name, "could not be fetched");
	  if (sys(NR_stat64, to, &st) < 0 || (u32)st.size != n || !hashed(to, sum)) { sys(NR_unlink, to); return say2(name, "is not what the list says: damaged or changed on the way; not installed"); } }
	return unpack(DIR "new.tgz", name, force);
}
static int unpack(const char *file, const char *name, int force)
{
	char n[40], sub[PATHS] = "", *meta, *w, *t, *old; int fd, r;
	sys(NR_mkdir, DIR "new", 0755); if (call("tar", "xzf", file, "-C", DIR "new", NULL) || !(meta = whole(DIR "new/.pkg"))) { sweep(); return say2(file, "this is no package"); }
	/* .pkg: "NAME VERSION [NEEDS..]", then what it is */
	t = line(meta); line(t); w = strchr(meta, ' '); if (w) *w++ = 0;
	if (!w || !good(meta) || strlen(meta) > 38 || (name && strcmp(name, meta))) { sweep(); return say2(file, "this is no package"); }
	memcpy(n, meta, strlen(meta) + 1); old = whole(cat3(DB, DIR "db/", n, ""));
	if (!force && each(sub, clash, old)) { sweep(); return 1; }
	if ((fd = sys(NR_open, DIR "db.new", 01101, 0644)) < 0) return fail(DIR, fd);
	ofd = fd; { char *x = strchr(w, ' '); if (x) *x++ = 0; pf("%s\n%s\n%s\n", w, x ? x : "", t); flush(); } ofd = 1;
	r = each(sub, enlist, &fd); sys(NR_close, fd); if (r) { sweep(); return 1; }
	sys(NR_sync); if (store(DIR "move.new", n, strlen(n))) { sweep(); return 1; }
	sys(NR_rename, DIR "move.new", DIR "move"); sys(NR_sync);	/* from here on it will be finished */
	if (moves(n)) return 1;
	pf("%s %s installed", n, w);
	{	/* a new version of the system waits in /data until it is written: that room should stay */
		u32 left = space(); if (left < ROOM) pf("; %u KB are left, an update needs about %u for a while, and 1400 when it skips versions", left, ROOM);
	}
	pc('\n'); flush(); return 0;
}
static int remove_(const char *name)
{
	char other[NAMELEN] = ""; const char *w, *r; u32 n;
	if (!good(name) || !there(cat3(DB, DIR "db/", name, ""))) return say2(name, "not installed");
	while (nextname(DIR "db", NULL, other, other) > 0) {	/* does somebody need it? */
		if (load(cat3(DB, DIR "db/", other, ""), L1, 512) <= 0 || !(r = strchr(L1, '\n'))) continue;
		for (r++; *r != '\n' && (n = word(&r, &w)); ) if (n == strlen(name) && !strncmp(w, name, n)) return say2(name, "is needed by"), say2(other, "remove that one first");
	}
	if (store(DIR "drop.new", name, strlen(name))) return 1;
	sys(NR_rename, DIR "drop.new", DIR "drop"); sys(NR_sync); gone(name); pf("%s removed\n", name); return 0;
}
static int no(const char *m) { bad(m); return 0; }
static char * __attribute__((noinline)) newlist(void)	/* fetches the list, checks it and keeps it; NULL when that failed, and why has been said */
{
	char *b, *p, *old; u8 k[32], sig[64]; u32 n, now = 0, was = 0;
	if (!source("key", URL, 200) || unhex(k, URL, 32) || !source("repo", URL, 200)) return (char *)no("no repository: put its address and key in /etc/pkg.conf");
	n = strlen(URL); if (URL[n - 1] == '/') n--; memcpy(URL + n, "/index", 7);
	if (call("wget", "-q", "-O", DIR "index.new", URL, NULL)) { sys(NR_unlink, DIR "index.new"); say2(URL, "could not be fetched"); return NULL; }
	b = whole(DIR "index.new"); sys(NR_unlink, DIR "index.new"); if (!b) return (char *)no("no list");
	for (p = b + strlen(b); p > b && !(p[-1] == '\n' && !strncmp(p, "signature ", 10)); p--) ;	/* the last line signs the ones before */
	if (p == b || unhex(sig, p + 10, 64) || crypto_ed25519_check(sig, k, (u8 *)b, p - b)) return (char *)no("the signature of the list is wrong; nothing was changed");
	*p = 0; if ((p = strstr(b, "\n#serial "))) now = num(p + 9, NULL);
	if ((old = whole(DIR "index")) && (p = strstr(old, "\n#serial "))) was = num(p + 9, NULL);
	if (now < was) return (char *)no("this list is older than the one that is here; nothing was changed");
	if (store(DIR "index.new", b, strlen(b))) { sys(NR_unlink, DIR "index.new"); return NULL; }
	sys(NR_rename, DIR "index.new", DIR "index"); return b;
}
static int update(void)
{
	char *b = newlist(), *p, *f[7]; int hits = 0; if (!b) return 1;
	for (p = b; (p = entry(p, f)); ) hits++;
	{ for (p = b; (p = entry(p, f)); ) if (!strncmp(f[0], "picolinux", 9)) { hits--; if (!strcmp(f[0], edition()) && newer(f[1], VERSION)) pf("PicoLinux %s is out, this is %s: update\n", f[1], VERSION); } }
	pf("%d packages\n", hits); return 0;
}
int ask(const char *q, char *b, u32 max, int hide);
static int take(const char *f, u32 f_, int listed);
void news_item(const char *p, const char *e, u32 cols);		/* news.c */
static void brings(const char *to)	/* the news of all versions after this one, up to that: lines "#news VERSION TEXT" of the list, which is signed */
{
	const char *p = idx, *e, *t; char v[24], was[24] = ""; u32 n, cols = width(1); if (cols < 30) cols = 80;
	if (cols > 96) cols = 96;
	for (; (p = strstr(p, "\n#news ")); p = e) {
		p += 7; if (!(e = strchr(p, '\n'))) break;
		for (n = 0; n < 23 && p[n] > ' '; n++) v[n] = p[n]; v[n] = 0; t = p + n;
		if (*t != ' ' || !newer(v, VERSION) || newer(v, to)) continue;
		if (strcmp(v, was)) { memcpy(was, v, 24); pf("New in %s:\n", v); }
		news_item(t - 1, e, cols);	/* it leaves out two characters in front */
	}
}
static u32 seal(u32 *len);	/* update.c */
static int lesser(const char *name, const char *to, char *file, char *sum, u32 *size)	/* is there a small update from exactly this system? "#small NAME SEAL TO SIZE SHA256" in the list */
{
	const char *p = idx, *w; char have[9]; u32 n, i, c = seal(&i); if (!c) return 0; for (i = 0; i < 8; i++) have[i] = "0123456789abcdef"[c >> (28 - 4 * i) & 15]; have[8] = 0;
	while ((p = strstr(p, "\n#small "))) {
		p += 8; n = word(&p, &w); if (n != strlen(name) || strncmp(w, name, n)) continue; n = word(&p, &w); if (n != 8 || strncmp(w, have, 8)) continue; n = word(&p, &w); if (n != strlen(to) || strncmp(w, to, n)) continue;
		word(&p, &w); *size = num(w, NULL); if (word(&p, &w) != 64) continue; memcpy(sum, w, 64); sum[64] = 0;
		n = strlen(name); memcpy(file, name, n); file[n++] = '-'; memcpy(file + n, have, 8); n += 8; file[n++] = '-'; i = strlen(to); memcpy(file + n, to, i); memcpy(file + n + i, ".upd", 5); return 1;
	}
	return 0;
}
static int __attribute__((noinline)) system_(int yes, int loud, int look)	/* the system itself, when the list has a newer one. loud: say so when there is none; look: only tell */
{
	static const char to[] = "/data/.update"; char *f[7], *p, a[4], sum[65], ver[24], file[64]; int small; const char *me_ = edition(); struct stat64 st; u32 n, l, size, left, want;
	for (p = idx; (p = entry(p, f)); ) if (!strcmp(f[0], me_)) break;
	if (!p) return loud ? bad("the list has no system in it, only packages") : 0;
	if (strlen(f[1]) > 23 || strlen(f[3]) != 64) return bad("damaged list");
	if (!newer(f[1], VERSION)) { if (loud) pf(newer(VERSION, f[1]) ? "This is PicoLinux %s, later than the newest one in the list, %s.\n" : "This is PicoLinux %s, the newest version.\n", VERSION, f[1]); return 0; }
	memcpy(ver, f[1], strlen(f[1]) + 1); memcpy(sum, f[3], 65); size = num(f[2], NULL); small = lesser(me_, ver, file, sum, &size);
	pf("PicoLinux %s is out, this is %s.\n", ver, VERSION); brings(ver);
	sys(NR_unlink, to); left = space(); want = size / 1024 + size / 15360 + 16;	/* a block of 64 KB takes 15 pieces of 4 KB, since each has a head */
	pf(small ? "Only what is different: %u KB. That needs %u KB in /data for a while, and there are %u.\n" : "It is %u KB, needs %u KB in /data for a while, and there are %u.\n", size / 1024, want, left); flush();
	if (left < want) return bad("there is not enough room on /data; nothing was changed.\n`pkg list` shows what could be removed, `du -a /data | sort -rn | head` what is large.");
	if (look) { ps("`update` installs it; files, settings and packages stay.\n"); return 0; }
	if (!yes) { struct termios t; if (!term(0, &t)) { ps("`update -y` installs it without a question.\n"); return 0; } ps("Files, settings and packages stay. The board restarts. "); ask("Install it now? [y/N] ", a, 4, 0); if ((a[0] | 32) != 'y') { ps("Nothing was changed.\n"); return 0; } }
	if (!source("repo", URL, 200)) return bad("no repository in /etc/pkg.conf"); n = strlen(URL); if (n && URL[n - 1] == '/') n--; URL[n++] = '/'; if (small) memcpy(URL + n, file, strlen(file) + 1); else { l = strlen(me_); memcpy(URL + n, me_, l); n += l; URL[n++] = '-'; l = strlen(ver); memcpy(URL + n, ver, l); memcpy(URL + n + l, ".up", 4); }
	if (call("wget", "-O", to, URL, NULL)) { sys(NR_unlink, to); return bad("the new version could not be fetched; nothing was changed"); }
	if (sys(NR_stat64, to, &st) < 0 || (u32)st.size != size || !hashed(to, sum)) { sys(NR_unlink, to); return bad("the new version is not what the list says; nothing was changed"); }
	return take(to, 0, 1);	/* the list, which is signed, has its sum */
}
static int online(u32 f_)	/* `update` alone: the newest list, then the system in it. Asks the network only now, because somebody asked */
{ sys(NR_mkdir, "/data/pkg", 0755); sys(NR_mkdir, DIR "db", 0755); resume(); return (idx = newlist()) ? system_(!!(f_ & 4), 1, f_ & 1) : 1; }
static int within(const char *a, const char *b)	/* capital letters or not */
{ for (; *a; a++) { u32 i; for (i = 0; b[i] && (a[i] | 32) == (b[i] | 32); i++) ; if (!b[i]) return 1; } return !*b; }
int pkg_main(int c, char **v)
{
	const char *k; char *p, *f[7], ver[64], n[NAMELEN] = ""; int i, r = 0, force = 0, yes = 0;
	if (me[0] == 'd' && c > 1 && v[1][0] == '-') { static const char *const d[] = { "l", "list", "L", "files", "i", "install", "r", "remove", "P", "remove", "s", "list" }; for (i = 0; i < 12 && v[1][1] != d[i][0]; i += 2) ; if (i < 12) v[1] = (char *)d[i + 1]; }	/* dpkg */
	for (i = 1; i < c; i++) if (!strcmp(v[i], "-y")) { yes = 1; memmove(v + i, v + i + 1, (c - i) * sizeof *v); c--; i--; }
	for (i = 1; i < c && v[i][0] == '-'; i++) force |= !strcmp(v[i], "--force") || !strcmp(v[i], "-f");
	v += i - 1; c -= i - 1; if (c < 2) return usage();
	k = v[1]; if (c > 2 && (!strcmp(k, "new") || !strcmp(k, "make"))) return call("sh", "/usr/share/pkg.sh", k, v[2], c > 3 ? v[3] : NULL, NULL);	/* for everybody, not only root */
	sys(NR_mkdir, "/data/pkg", 0755); sys(NR_mkdir, DIR "db", 0755); resume();
	for (i = 2; i < c; i++) if (!strcmp(v[i], "--force") || !strcmp(v[i], "-f")) { force = 1; memmove(v + i, v + i + 1, (c - i) * sizeof *v); c--; i--; }
	if (!strcmp(k, "update")) return update();
	if ((!strcmp(k, "install") || !strcmp(k, "add")) && c > 2) { for (i = 2; i < c; i++) { u32 l = strlen(v[i]); depth = 0; r |= l > 4 && !strcmp(v[i] + l - 4, ".tgz") ? unpack(v[i], NULL, force) : install(v[i], force, 0); } return r; }
	if ((!strcmp(k, "remove") || !strcmp(k, "del")) && c > 2) { for (i = 2; i < c; i++) r |= remove_(v[i]); return r; }
	if (!strcmp(k, "upgrade")) { lists(); while (nextname(DIR "db", NULL, n, n) > 0) for (p = idx; (p = entry(p, f)); ) if (!strcmp(f[0], n)) { depth = 0; r |= install(n, force, 1); break; } return r | system_(yes, 0, 0); }
	if (!strcmp(k, "search")) { for (lists(), p = idx; (p = entry(p, f)); ) if (c < 3 || within(f[0], v[2]) || within(f[6], v[2])) { pf("%-16s %-8s %s%s\n", f[0], f[1], f[6], version(f[0], ver) ? newer(f[1], ver) ? " [older one installed]" : " [installed]" : ""); r++; } return !r; }
	if (!strcmp(k, "list")) { while (nextname(DIR "db", NULL, n, n) > 0) { char *q; if (load(cat3(DB, DIR "db/", n, ""), L1, 512) <= 0) continue; q = line(line(L1)); line(q); pf("%-16s %-8s %s\n", n, L1, q); } return 0; }
	if (!strcmp(k, "files") && c > 2) { if (!good(v[2]) || !(p = whole(cat3(DB, DIR "db/", v[2], "")))) return say2(v[2], "not installed"); for (i = 0; *p; i++, p = f[0]) { f[0] = line(p); if (i > 2) pf("/usr/local/%s\n", p); } return 0; }
	return usage();
}
#include "store.c"
#include "update.c"
