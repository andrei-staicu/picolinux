/* Who owns what, and commands that change who one is: su, sudo, adduser, deluser, id, whoami, chown. Included by system.c.
 * There are no passwords here: SSH and USB let one in as root, and from there on only root can become somebody else. */
#define GPIO 997	/* the group that may use pins and devices; the kernel knows it, too */
static const char *entry(const char *file, const char *name, u32 id, char *b, u32 n)	/* the line of a name, or of a number when name is NULL */
{
	char *p, *e; long r = load(file, b, n); if (r <= 0) return NULL;
	for (p = b; *p; p = e) { char *q; for (e = p; *e && *e != '\n'; e++) ; if (*e) *e++ = 0; if (!(q = strchr(p, ':'))) continue; if (name ? (u32)(q - p) == strlen(name) && !strncmp(p, name, q - p) : q[1] && q[2] == ':' && q[3] >= '0' && q[3] <= '9' && num(q + 3, NULL) == id) return p; }
	return NULL;
}
static char *part(const char *line, int n) { while (n-- && line) line = strchr(line, ':') ? strchr(line, ':') + 1 : NULL; return (char *)line; }
void ownername(u32 id, int group, char *b)	/* its name, at most 15 characters, or the number */
{
	char t[600]; const char *l; u32 i = 0; if (!id) { memcpy(b, "root", 5); return; }
	if ((l = entry(group ? "/etc/group" : "/etc/passwd", NULL, id, t, sizeof t))) { for (; l[i] != ':' && i < 15; i++) b[i] = l[i]; b[i] = 0; return; }
	{ char d[12]; int k = 12; do d[--k] = '0' + id % 10; while (id /= 10); memcpy(b, d + k, 12 - k); b[12 - k] = 0; }
}
struct person { u32 uid, gid, groups[6]; int n; char name[24], home[48], shell[24]; };
static int person(const char *name, struct person *p)
{
	char t[600], *q, *e; const char *l = entry("/etc/passwd", name, 0, t, sizeof t); u32 i; if (!l) return -1;
	memset(p, 0, sizeof *p); p->uid = num(part(l, 2), NULL); p->gid = num(part(l, 3), NULL); if (strlen(name) > 23) return -1; memcpy(p->name, name, strlen(name));
	if ((q = part(l, 5))) { for (i = 0; q[i] && q[i] != ':' && i < 47; i++) p->home[i] = q[i]; } if ((q = part(l, 6))) for (i = 0; q[i] && i < 23; i++) p->shell[i] = q[i]; if (!p->home[0]) p->home[0] = '/'; if (!p->shell[0]) memcpy(p->shell, "/bin/sh", 8);
	if (load("/etc/group", t, sizeof t) > 0) for (q = t; *q; q = e) {	/* where the name stands in the last field */
		char *m; for (e = q; *e && *e != '\n'; e++) ; if (*e) *e++ = 0;
		for (m = part(q, 3); m && *m && p->n < 6; ) { u32 k = 0; while (m[k] && m[k] != ',') k++; if (k == strlen(name) && !strncmp(m, name, k)) { p->groups[p->n++] = num(part(q, 2), NULL); break; } m += k + (m[k] == ','); } }
	return 0;
}
static long become(struct person *p) { long r = sys(206, p->n, p->groups); if (r >= 0) r = sys(210, p->gid, p->gid, p->gid); if (r >= 0) r = sys(208, p->uid, p->uid, p->uid); return r; }
static u32 uid(void) { return sys(201); }
long be_user(u32 id) { char n[16]; struct person p; if (!id) return 0; ownername(id, 0, n); if (person(n, &p) < 0 || p.uid != id) return -1; return become(&p); }	/* for good, with all his groups; root stays root */
int whoami_main(int c, char **v) { char b[16]; (void)c; (void)v; ownername(uid(), 0, b); pf("%s\n", b); return 0; }
int id_main(int c, char **v)
{
	u32 f = opts(&c, &v, "ugnG", NULL) | (me[0] == 'g' ? 12 : 0), u = uid(), g = sys(202), l[8]; char b[16], d[16]; struct person p; long n, i;
	if (c && person(v[0], &p) < 0) return fail(v[0], 2); if (c) u = p.uid, g = p.gid, n = p.n, memcpy(l, p.groups, sizeof p.groups); else n = sys(205, 8, l);
	ownername(u, 0, b); ownername(g, 1, d);
	if (f & 11) { if (f & 8) { for (i = 0; i < n; i++) if (l[i] != g) { if (f & 4) { ownername(l[i], 1, b); pf("%s ", b); } else pf("%u ", l[i]); } f |= 2; } if (f & 4) pf("%s\n", f & 2 ? d : b); else pf("%u\n", f & 2 ? g : u); return 0; }
	pf("uid=%u(%s) gid=%u(%s) groups=%u(%s)", u, b, g, d, g, d); for (i = 0; i < n; i++) if (l[i] != g) { ownername(l[i], 1, b); pf(",%u(%s)", l[i], b); } pc('\n'); return 0;
}
static const char *named(const char *n, const char *val, char *b) { u32 l = strlen(n); memcpy(b, n, l); memcpy(b + l, val, strlen(val) + 1); return b; }
int su_main(int c, char **v)	/* su [-] [NAME] [-c COMMAND]; sudo or runuser [-u NAME] [COMMAND..] */
{
	struct person p; const char *name = "root", *text = NULL; char *a[4], *e[24], home[56], user[32], log[32], shell[32], path[120]; int i = 1, n = 0, k, fresh = 0, su = me[1] == 'u' && !me[2]; long r;
	if (su) { for (; i < c; i++) if (!strcmp(v[i], "-") || !strcmp(v[i], "-l")) fresh = 1; else if (!strcmp(v[i], "-c") && i + 1 < c) text = v[++i]; else if (v[i][0] == '-') return usage(); else name = v[i]; }
	else for (; i < c && v[i][0] == '-'; i++) if (!strcmp(v[i], "-u") && i + 1 < c) name = v[++i]; else if (!strcmp(v[i], "-i")) fresh = 1; else if (!strcmp(v[i], "--")) { i++; break; }
	if (person(name, &p) < 0) return bad("there is no such user; adduser NAME makes one");
	if (uid() && uid() != p.uid) return bad("only root can become somebody else");
	if (uid() != p.uid && (r = become(&p)) < 0) return fail(name, r);
	for (k = 0; environ[k] && n < 19; k++) if (strncmp(environ[k], "HOME=", 5) && strncmp(environ[k], "USER=", 5) && strncmp(environ[k], "LOGNAME=", 8) && strncmp(environ[k], "SHELL=", 6)) e[n++] = environ[k];
	e[n++] = (char *)named("HOME=", p.home, home); e[n++] = (char *)named("USER=", p.name, user); e[n++] = (char *)named("LOGNAME=", p.name, log); e[n++] = (char *)named("SHELL=", p.shell, shell); e[n] = NULL; environ = e;
	if (fresh && sys(NR_chdir, p.home) < 0) sys(NR_chdir, "/");
	if (!su && i < c) { const char *w = whereis(v[i], path); r = sys(NR_execve, w, v + i, e); return fail(v[i], r), 127; }
	k = 0; { const char *w = p.shell, *q; for (q = w; *q; q++) if (*q == '/') w = q + 1; a[k++] = !strcmp(w, "sh") ? fresh ? "-sh" : "sh" : (char *)w; } if (text) a[k++] = "-c", a[k++] = (char *)text; a[k] = NULL; return fail(p.shell, sys(NR_execve, p.shell, a, e));
}
static int plain(const char *n) { u32 i; for (i = 0; n[i]; i++) if (!((n[i] >= 'a' && n[i] <= 'z') || (i && ((n[i] >= '0' && n[i] <= '9') || n[i] == '-' || n[i] == '_')))) return 0; return i && i < 16; }
static long rewrite(const char *file, char *b) { char t[40]; u32 l = strlen(file); long r; memcpy(t, file, l); memcpy(t + l, ".new", 5); if (store(t, b, strlen(b))) return -1; sys(NR_chmod, t, 0644); r = sys(NR_rename, t, file); return r; }
static void drop(char *b, const char *name)	/* its line, and its name in the lists of members */
{
	char *p, *e; u32 l = strlen(name);
	for (p = b; *p; ) { for (e = p; *e && *e != '\n'; e++) ; e += *e == '\n'; if (!strncmp(p, name, l) && p[l] == ':') { memmove(p, e, strlen(e) + 1); continue; }
		{ char *m = strstr(p, name); while (m && m < e) { if ((m[-1] == ',' || m[-1] == ':') && (m[l] == ',' || m[l] == '\n' || !m[l]) && m > p) { char *s = m, *z = m + l; if (*z == ',') z++; else if (s[-1] == ',') s--; memmove(s, z, strlen(z) + 1); e -= z - s; m = strstr(s, name); } else m = strstr(m + 1, name); } } p = e; }
}
int adduser_main(int c, char **v)	/* adduser [--no-pins] NAME; deluser NAME */
{
	char b[700], line[120], *q, *p; int pins = 1; u32 id = 1000; long r; struct person w; const char *n; int del = me[0] == 'd' || me[4] == 'd';
	if (c > 1 && !strcmp(v[1], "--no-pins")) pins = 0, v++, c--; if (c != 2) return usage(); n = v[1]; if (uid()) return bad("only root can do this");
	if (del) { if (person(n, &w) < 0 || w.uid < 1000) return bad("there is no such user, or it belongs to the system"); if (load("/etc/passwd", b, sizeof b) <= 0) return 1; drop(b, n); if (rewrite("/etc/passwd", b) < 0) return 1; if (load("/etc/group", b, sizeof b) <= 0) return 1; drop(b, n); if (rewrite("/etc/group", b) < 0) return 1; pf("%s stays; rm -r removes it\n", w.home); return 0; }
	if (!plain(n)) return bad("a name has 1 to 15 small letters, digits, - or _"); if (person(n, &w) >= 0) return bad("this user exists already");
	if ((r = load("/etc/passwd", b, sizeof b)) <= 0 || r > 520) return bad("/etc/passwd is full"); for (q = b; (q = strstr(q, ":x:")); ) { u32 k = num(q + 3, NULL); q += 3; if (k >= id && k < 60000) id = k + 1; }
	if (b[r - 1] != '\n') b[r++] = '\n', b[r] = 0;
	{ char d[8]; int k = 8; u32 x = id; d[--k] = 0; do d[--k] = '0' + x % 10; while (x /= 10); p = line; q = d + k;
	  #define PUT(s) (memcpy(p, s, strlen(s)), p += strlen(s))
	  PUT(n); PUT(":x:"); PUT(q); PUT(":"); PUT(q); PUT("::/home/"); PUT(n); PUT(":/bin/sh\n"); *p = 0; memcpy(b + r, line, p - line + 1); if (rewrite("/etc/passwd", b) < 0) return 1;
	  if ((r = load("/etc/group", b, sizeof b)) <= 0 || r > 540) return bad("/etc/group is full"); if (b[r - 1] != '\n') b[r++] = '\n', b[r] = 0;
	  if (pins && (q = (char *)strstr(b, "gpio:x:"))) { char *z; u32 l = strlen(n); for (z = q; *z != '\n'; z++) ; { int more = z[-1] != ':'; memmove(z + l + more, z, strlen(z) + 1); if (more) *z++ = ','; memcpy(z, n, l); r += l + more; } }
	  q = d + k; p = line; PUT(n); PUT(":x:"); PUT(q); PUT(":\n"); *p = 0; memcpy(b + r, line, p - line + 1); if (rewrite("/etc/group", b) < 0) return 1; }
	p = line; PUT("/home/"); PUT(n); *p = 0; r = sys(NR_mkdir, line, 0755); if (r < 0 && r != -17) return fail(line, r); sys(212, line, id, id);
	pf("%s is user %u with the home %s%s. su - %s starts a shell as %s; a key for SSH: sshkey add --only 'su - %s'\n", n, id, line, pins ? " and may use the pins" : "", n, n, n); return 0;
}
static int own_(const char *path, u32 u, u32 g, int deep)
{
	struct stat64 st; long r = sys(198, path, u, g); char name[NAMELEN] = ""; int bad_ = 0; if (r < 0) return fail(path, r);
	if (deep && sys(NR_lstat64, path, &st) >= 0 && ISDIR(st.mode)) while (nextname(path, ALL, name, name) > 0) { char q[256]; u32 a = strlen(path), l = strlen(name); if (a + l > 253) return 1; memcpy(q, path, a); q[a] = '/'; memcpy(q + a + 1, name, l + 1); bad_ |= own_(q, u, g, 1); }
	return bad_;
}
int chown_main(int c, char **v)	/* chown [-R] NAME[:GROUP] FILE..; chgrp [-R] GROUP FILE.. */
{
	u32 f = opts(&c, &v, "RhfvL", NULL), u = ~0u, g = ~0u; char t[600], *s; const char *l; int i, r = 0; if (c < 2) return usage();
	s = v[0]; if (me[2] != 'g') { char *k = strchr(s, ':'); if (k) *k++ = 0; if (*s) { if (*s >= '0' && *s <= '9') u = num(s, NULL); else if ((l = entry("/etc/passwd", s, 0, t, sizeof t))) { u = num(part(l, 2), NULL); if (k && !*k) g = num(part(l, 3), NULL); } else return bad("there is no such user"); } s = k && *k ? k : NULL; }
	if (s) { if (*s >= '0' && *s <= '9') g = num(s, NULL); else if ((l = entry("/etc/group", s, 0, t, sizeof t))) g = num(part(l, 2), NULL); else return bad("there is no such group"); }
	for (i = 1; i < c; i++) r |= own_(v[i], u, g, f & 1); return r;
}
