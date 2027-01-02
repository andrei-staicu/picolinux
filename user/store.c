/*
 * store: the packages of the repository on the screen, to look around in, with keys and mouse. Part of pkg.c, whose list and
 * signatures it uses; what is put in or taken out goes through `pkg` itself.
 * It needs a few KB while it runs and nothing in the memory that every process has.
 */
#define SHELF 128
struct shop {
	char *at[SHELF];			/* where a line of the list begins */
	u8 state[SHELF], show[SHELF];	/* 0 not here, 1 installed, 2 there is a newer one; those of this page */
	int n, shown, sel, top, tab, W, H, wide, list, rows, left, dirty, lack;	/* lack: KB that were not there for the list */
	char find[24], msg[100]; int finding;
	struct { short x, y, w; char what; } hot[20]; int hots;	/* what a click means */
	struct termios calm, wild; u32 room;
};
static const char kinds[] = "all\0All\0game\0Games\0ai\0AI\0robot\0Robots\0web\0Web\0home\0Home\0tool\0Tools\0mine\0Installed";	/* a table of pointers would live in RAM */
static const char *kind(int i) { const char *p = kinds; while (i--) p += strlen(p) + 1; return p; }
#define TABS 8
#define BERRY "\033[48;5;125m\033[38;5;231m"
#define PINK "\033[38;5;204m"
#define LEAF "\033[38;5;78m"
#define GREY "\033[38;5;245m"
#define PLAIN "\033[0m"
static void spot(int x, int y) { pf("\033[%d;%dH", y + 1, x + 1); }
static void cols(const char *s, int w, int pad)	/* at most w columns of it */
{ for (; *s && w > 0; s++, w--) pc(*s); while (pad && w-- > 0) pc(' '); }
static void hot(struct shop *s, int x, int y, int w, int what) { if (s->hots < 20) s->hot[s->hots].x = x, s->hot[s->hots].y = y, s->hot[s->hots].w = w, s->hot[s->hots++].what = what; }
static int press_(struct shop *s, int x, int y, const char *t, int what, int main_)	/* a button; the column behind it */
{ int w = strlen(t) + 4; spot(x, y); pf("%s  %s  " PLAIN, main_ ? BERRY "\033[1m" : "\033[48;5;238m\033[38;5;231m", t); hot(s, x, y, w, what); return x + w + 2; }
static int wrapped(const char *t, int x, int y, int w, int last)	/* the row after it */
{
	while (*t && y < last) { int n = 0, cut = 0; while (t[n] && n < w) { if (t[n] == ' ') cut = n; n++; } if (t[n] && t[n] != ' ' && cut) n = cut; spot(x, y++); cols(t, n, 0); t += n; while (*t == ' ') t++; }
	return y;
}
static void sizes(u32 n, char *b)	/* "12 KB", "1.4 MB" */
{ u32 k = (n + 1023) / 1024; int i = 0; char d[8]; if (k >= 1024) { u32 m = k * 10 / 1024; b[i++] = '0' + m / 10 % 10; b[i++] = '.'; b[i++] = '0' + m % 10; memcpy(b + i, " MB", 4); return; } { int j = 0; do d[j++] = '0' + k % 10; while (k /= 10); while (j) b[i++] = d[--j]; } memcpy(b + i, " KB", 4); }
static u32 room_(void) { struct { u32 type, bs; u64 blocks, bfree, bavail, files, ffree; u32 x[12]; } s; return sys(NR_statfs64, "/data", 88, &s) >= 0 ? (u32)s.bavail * s.bs : 0; }
static int alike_(const char *a, const char *b) { return within(a, b); }
static void choose(struct shop *s)	/* which of them this page shows */
{
	int i; char *f[10]; s->shown = 0; for (i = 0; i < s->n; i++) { entries(s->at[i], f, 10); if (s->tab == TABS - 1 ? !s->state[i] : s->tab && strcmp(f[7], kind(2 * s->tab))) continue; if (s->find[0] && !alike_(f[0], s->find) && !alike_(f[6], s->find)) continue; s->show[s->shown++] = i; }
	if (s->sel >= s->shown) s->sel = s->shown ? s->shown - 1 : 0; s->top = 0; s->dirty = 1;
}
static int stock(struct shop *s, int fresh)	/* what there is, and what of it is here; fresh: reads the list again */
{
	char *p, *q, *f[10], v[64]; int fd; u32 len; if (fresh) { if (idx) sys(NR_munmap, idx, s->room); idx = NULL; if ((fd = sys(NR_open, DIR "index", 0, 0)) >= 0) { struct stat64 is; idx = readall(fd, &len, &s->room); s->lack = !idx && sys(197, fd, &is) >= 0 ? ((u32)is.size / 4096 + 1) * 4 : 0; sys(NR_close, fd); } } s->n = 0; if (!idx) { choose(s); return -1; }
	for (p = idx; s->n < SHELF && (q = p, p = entries(p, f, 10)); ) { if (!strncmp(f[0], "picolinux", 9)) continue; while (*q == '#') { while (*q && *q != '\n') q++; if (*q) q++; } s->at[s->n] = q; { char name[40], ver[40]; u32 l = strlen(f[1]); memcpy(name, f[0], strlen(f[0]) + 1); if (l > 39) l = 39; memcpy(ver, f[1], l); ver[l] = 0; s->state[s->n++] = !version(name, v) ? 0 : newer(ver, v) ? 2 : 1; } }
	choose(s); return s->n;
}
static void details(struct shop *s, int x, int w)
{
	char *f[10], b[16]; int i, y = 3, st, at = x, last = s->H - 5; if (!s->shown) return; i = s->show[s->sel]; entries(s->at[i], f, 10); st = s->state[i];
	spot(x, y); pf("\033[1m" PINK "%s" PLAIN GREY "  %s", f[0], f[1]); sizes(num(f[2], NULL), b); pf("  %s" PLAIN, b); y += 2;
	ps("\033[1m"); y = wrapped(f[6], x, y, w, last); ps(PLAIN); y++; y = wrapped(f[9], x, y, w, last); if (f[5][0] && y < last) { y++; spot(x, y); ps(GREY "needs "); cols(f[5], w - 6, 0); ps(PLAIN); }
	y = s->H - 4; if (!st) at = press_(s, at, y, "Install", 'i', 1); else { if (st == 2) at = press_(s, at, y, "Update", 'i', 1); if (f[8][0]) at = press_(s, at, y, "Open", 'o', st == 1); press_(s, at, y, "Remove", 'd', 0); }
}
static void picture(struct shop *s)	/* the whole screen */
{
	u16 ws[4] = { 0 }; char *f[10], b[16]; int i, x, y; sys(NR_ioctl, 1, 0x5413, ws); s->H = ws[0] ? ws[0] : 24; s->W = ws[1] ? ws[1] : 80; s->wide = s->W >= 72; s->list = s->wide ? s->W * 2 / 5 : s->W - 2; if (s->list > 44) s->list = 44; s->rows = (s->H - 5) / 2; s->hots = 0; s->dirty = 0;
	if (s->sel < s->top) s->top = s->sel; if (s->sel >= s->top + s->rows) s->top = s->sel - s->rows + 1; ps("\033[?25l" PLAIN "\033[2J");
	spot(0, 0); ps(BERRY "\033[1m"); cols("  Store", s->W, 1); { u32 r = room_(); sizes(r, b); x = s->W - strlen(b) - 7; spot(x, 0); pf("%s free" PLAIN, b); }
	for (i = x = 0; i < TABS && x + 4 < s->W; i++) { int w = strlen(kind(2 * i + 1)) + 2; if (x + w > s->W) break; spot(x, 1); pf("%s %s " PLAIN, i == s->tab ? "\033[48;5;238m\033[38;5;231m\033[1m" : GREY, kind(2 * i + 1)); hot(s, x, 1, w, i + 1); x += w; }
	if (s->finding || s->find[0]) { spot(x + 2, 1); pf(PINK "/%s%s" PLAIN, s->find, s->finding ? "_" : ""); }
	if (!s->shown) { spot(2, 4); if (s->lack) { pf("The list needs %u KB of memory in one piece,", s->lack); spot(2, 5); ps("and there is less just now. Packages are still there."); spot(2, 7); ps("Close windows or programs, then u." ); spot(2, 8); ps("`tailscale down` gives back the most."); } else if (!s->n) ps("No list yet: u fetches it."); else ps(s->tab == TABS - 1 ? "Nothing is installed yet." : "Nothing here."); }
	if (s->wide || !s->left) for (y = 3, i = s->top; i < s->shown && i < s->top + s->rows; i++, y += 2) {
		int k = s->show[i], on = i == s->sel; const char *t; entries(s->at[k], f, 10); t = s->state[k] == 2 ? "update" : s->state[k] ? "installed" : ""; spot(1, y); if (on) ps("\033[48;5;236m"); pf("%s\033[1m %s", on ? PINK : "", ""); cols(f[0], s->list - 12, 1); pf("\033[22m%s%10s \033[39m", s->state[k] == 2 ? PINK : LEAF, t);
		spot(1, y + 1); pf(GREY " "); cols(f[6], s->list - 2, 1); ps(" " PLAIN); hot(s, 1, y, -s->list, 64 + i - s->top);
	}
	if (s->wide) details(s, s->list + 4, s->W - s->list - 6); else if (s->left) details(s, 2, s->W - 4);
	spot(0, s->H - 1); if (s->msg[0]) { ps(PINK " "); cols(s->msg, s->W - 2, 0); } else { ps(GREY " "); cols(s->wide ? "arrows choose   Tab page   Enter install or open   d remove   / find   u refresh   q quit" : "Enter details  Tab page  d remove  q quit", s->W - 2, 0); } ps(PLAIN); flush();
}
static void word_(struct shop *s, const char *a, const char *b, const char *c) { u32 n = 0, i; const char *const t[] = { a, b, c }; for (i = 0; i < 3; i++) { const char *p = t[i]; while (*p && n < sizeof s->msg - 1) s->msg[n++] = *p == '\n' ? ' ' : *p, p++; } s->msg[n] = 0; s->dirty = 1; }
static void people(struct shop *s, int on)	/* the terminal for the store, or as it was */
{ if (on) { ps("\033[?1049h\033[?1000h\033[?1006h"); flush(); sys(NR_ioctl, 0, 0x5402, &s->wild); } else { ps("\033[?1000l\033[?1006l\033[?25h\033[?1049l"); flush(); sys(NR_ioctl, 0, 0x5402, &s->calm); } }
static int follows_(struct shop *s, const char *cmd, const char *name, int load_)	/* runs it, and tells how much of the package has come */
{
	int pid, st = 1, old = -1, k; struct stat64 is; char b[24], *f[10]; u32 all = 0; const char *const w[] = { "sh", "-c", cmd, NULL }; if (load_ && s->shown) entries(s->at[s->show[s->sel]], f, 10), all = num(f[2], NULL);
	if (!(pid = vfork())) { sys(NR_execve, "/bin/sh", w, environ); sys(NR_exit, 127); } if (pid < 0) return 1;
	while ((k = sys(NR_wait4, pid, &st, 1, 0)) == 0) { nap(250); if (!all || sys(NR_stat64, DIR "new.tgz", &is) < 0) continue; k = (u32)is.size / (all / 100 + 1); if (k > 100) k = 100; if (k == old) continue; old = k; { int i = 0; if (k > 99) b[i++] = '1'; if (k > 9) b[i++] = '0' + k / 10 % 10; b[i++] = '0' + k % 10; memcpy(b + i, " %", 3); } if ((u32)is.size >= all) word_(s, "Putting ", name, " in its place ..."); else word_(s, "Getting ", name, " ... "), memcpy(s->msg + strlen(s->msg), b, strlen(b) + 1);
		spot(1, s->H - 1); ps(PINK); cols(s->msg, s->W - 3, 1); ps(PLAIN); flush(); }
	return k < 0 || st;
}
static void glue(char *o, const char *a, const char *b, const char *c, const char *d) { const char *p[] = { a, b, c, d }; int i; for (i = 0; i < 4; i++) { u32 n = strlen(p[i]); memcpy(o, p[i], n); o += n; } *o = 0; }
static int does(struct shop *s, const char *verb, const char *name)	/* `pkg VERB NAME`, its last line below */
{
	char c[120], b[400], *p, *q; long r; int st; cat3(c, "pkg ", verb, " "); { u32 n = strlen(c); memcpy(c + n, name, strlen(name) + 1); n += strlen(name); memcpy(c + n, " > " DIR "log 2>&1", sizeof " > " DIR "log 2>&1"); }
	word_(s, !strcmp(verb, "install") ? "Getting " : !strcmp(verb, "remove") ? "Removing " : "Looking for news", name, " ..."); picture(s); st = follows_(s, c, name, !strcmp(verb, "install"));
	r = load(DIR "log", b, sizeof b); sys(NR_unlink, DIR "log"); for (p = q = b; r > 0 && *p; p++) if (*p == '\n' && p[1]) q = p + 1; word_(s, r > 0 ? q : st ? "It did not work." : "Done.", "", ""); return st;
}
static void again(struct shop *s, const char *name, int fresh) { int i; char *f[10]; stock(s, fresh); for (i = 0; i < s->shown; i++) { entries(s->at[s->show[i]], f, 10); if (!strcmp(f[0], name)) s->sel = i; } }
static int waits(struct shop *s)	/* a key; 1000 + n: a click on something; 0: nothing */
{
	u8 c, b[24]; int n = 0, i; struct { int fd; short ev, re; } p = { 0, 1, 0 }; while (sys(NR_poll, &p, 1, 500) == 0) { u16 w[4] = { 0 }; sys(NR_ioctl, 1, 0x5413, w); if (w[1] && (w[0] != s->H || w[1] != s->W)) { s->dirty = 1; return 0; } }
	if (sys(NR_read, 0, &c, 1) != 1) return 'q'; if (c != 27) return c; if (sys(NR_poll, &p, 1, 60) <= 0) return 27; while (n < 23 && sys(NR_poll, &p, 1, 60) > 0 && sys(NR_read, 0, b + n, 1) == 1) { n++; if (n > 1 && ((b[n - 1] | 32) >= 'a' || b[n - 1] == '~')) break; } b[n] = 0;
	if (b[1] == '<') { const char *e; u32 k = num((char *)b + 2, &e), x = num(e + 1, &e) - 1, y = num(e + 1, &e) - 1; if (*e != 'M') return 0; if (k == 64) return 'k'; if (k == 65) return 'j'; if (k) return 0; for (i = 0; i < s->hots; i++) { int w = s->hot[i].w, tall = w < 0; if (tall) w = -w; if ((int)x >= s->hot[i].x && (int)x < s->hot[i].x + w && ((int)y == s->hot[i].y || (tall && (int)y == s->hot[i].y + 1))) return 1000 + s->hot[i].what; } return 0; }
	c = b[1]; return c == 'A' ? 'k' : c == 'B' ? 'j' : c == 'C' ? '\t' : c == 'D' ? 'Z' : c == 'Z' ? 'Z' : c == '3' ? 'd' : c == '5' ? 'b' : c == '6' ? ' ' : 0;
}
static int sure(struct shop *s, const char *name) { int k; word_(s, "Remove ", name, "? y or n"); picture(s); while (!(k = waits(s)) || k >= 1000) if (s->dirty) picture(s); s->msg[0] = 0; s->dirty = 1; return (k | 32) == 'y'; }
int store_main(int c, char **v)
{
	struct shop *s; struct stat64 st; struct ts t; int k, i; char name[40], *f[10]; if (c > 2 || (c == 2 && !good(v[1]))) return usage();
	if (!term(0, NULL) || !term(1, NULL)) return bad("this needs a terminal; with ssh, use ssh -t. `pkg` does the same with words"); if (BADPTR(s = (void *)sys(NR_mmap2, 0, sizeof *s, 3, 0x22, -1, 0))) return fail("store", 12); term(0, &s->calm);
	sys(NR_mkdir, "/data/pkg", 0755); sys(NR_mkdir, DIR "db", 0755); s->wild = s->calm; s->wild.l &= ~(1 | 2 | 8); s->wild.i &= ~0x500; s->wild.cc[6] = 1; s->wild.cc[5] = 0; people(s, 1);
	sys(NR_clock_gettime, 0, &t); i = sys(NR_stat64, DIR "index", &st); stock(s, 1); if (i < 0 || (u32)t.s - st.mt > 86400) { if (does(s, "update", "")) { if (i < 0) word_(s, s->msg, "   u tries again", ""); } stock(s, 1); }
	if (c == 2) for (i = 0; i < s->shown; i++) { entries(s->at[s->show[i]], f, 10); if (!strcmp(f[0], v[1])) s->sel = i, s->left = 1; }
	for (s->dirty = 1; ; ) {
		if (s->dirty) picture(s); k = waits(s); if (!k) continue; if (s->msg[0]) s->msg[0] = 0, s->dirty = 1; if (k > 1000 && k < 1000 + 32) { s->tab = k - 1001; s->sel = 0; choose(s); continue; } if (k >= 1064 && k < 1064 + 32) { i = s->top + k - 1064; if (i < s->shown) { if (i == s->sel) s->left = 1; s->sel = i; if (!s->wide) s->left = 1; s->dirty = 1; } continue; } if (k >= 1000) k -= 1000;
		else if (s->finding) { u32 n = strlen(s->find); if (k == '\r' || k == '\n') s->finding = 0; else if (k == 27) s->finding = 0, s->find[0] = 0; else if (k == 127 || k == 8) { if (n) s->find[n - 1] = 0; } else if (k > 32 && k < 127 && n < 22) s->find[n] = k, s->find[n + 1] = 0; choose(s); continue; }
		name[0] = 0; if (s->shown) { entries(s->at[s->show[s->sel]], f, 10); memcpy(name, f[0], strlen(f[0]) + 1); } i = s->shown ? s->state[s->show[s->sel]] : 0; if (k == '\r' || k == '\n') { if (!s->wide && !s->left) { s->left = 1; s->dirty = 1; continue; } k = i == 1 ? 'o' : 'i'; }
		if (k == 'q' || k == 3 || k == 27) { if (s->left && !s->wide) { s->left = 0; s->dirty = 1; continue; } if (k == 27 && s->find[0]) { s->find[0] = 0; choose(s); continue; } break; }
		if (k == 'j' && s->sel + 1 < s->shown) s->sel++, s->dirty = 1; if (k == 'k' && s->sel) s->sel--, s->dirty = 1; if (k == ' ') { s->sel += s->rows; if (s->sel >= s->shown) s->sel = s->shown ? s->shown - 1 : 0; s->dirty = 1; } if (k == 'b') { s->sel -= s->rows; if (s->sel < 0) s->sel = 0; s->dirty = 1; }
		if (k == '\t' || k == 'Z') { s->tab = (s->tab + (k == 'Z' ? TABS - 1 : 1)) % TABS; s->sel = 0; choose(s); } if (k == '/') { s->finding = 1; s->dirty = 1; } if (k == 'u') { does(s, "update", ""); again(s, name, 1); }
		if (k == 'i' && name[0] && i != 1) { does(s, "install", name); again(s, name, 0); } if (k == 'd' && name[0] && i && sure(s, name)) { does(s, "remove", name); again(s, name, 0); }
		if (k == 'o' && name[0] && i) { char cmd[100]; entries(s->at[s->show[s->sel]], f, 10); if (!f[8][0] || strlen(f[8]) > 98) { word_(s, name, " is used by other programs: pkg files ", name); continue; } memcpy(cmd, f[8], strlen(f[8]) + 1); people(s, 0); flush(); { char l[260]; const char *const w[] = { "sh", "-c", l, NULL }; glue(l, "trap : 2; ", cmd, "; trap 2; echo; printf '\033[90m[ Enter: back to the store ]\033[0m'; read x; exec store ", name); sys(NR_execve, "/bin/sh", w, environ); people(s, 1); s->dirty = 1; } }	/* the program gets the memory of the store, which begins again after it */
	}
	people(s, 0); return 0;
}
