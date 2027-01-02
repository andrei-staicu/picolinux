/* The programs of the desktop other than the terminal. */
#include "desk.h"
/* A program draws its buttons with btn(). To find out what was hit, it is drawn once more into nothing. */
static int hx = -1, hy, hit, ox, oy, nested;	/* ox, oy: where the window's inside begins */
static int btn(int id, int x, int y, const char *s, int on) { int n = 2; const char *p = s; while (*p) n += (*p++ & 0xc0) != 0x80; if (hx >= x - ox && hx < x - ox + n && hy == y - oy) hit = id; button(x, y, s, on); return n + 1; }
static void zone_(int id, int x, int y, int w, int h) { if (hx >= x - ox && hx < x - ox + w && hy >= y - oy && hy < y - oy + h) hit = id; }
static int probe(struct win *w, int x, int y) { struct box c = clip; clip.w = clip.h = 0; hx = x; hy = y; hit = 0; app[w->app]->draw(w, w->x, w->y + 1, w->w, w->h - 1); hx = -1; clip = c; return hit; }
static void back(int x, int y, int w, int h) { if (!nested) ox = x, oy = y; fill(x, y, w, h, PAGE); }
static char *join(char *b, const char *d, const char *n) { u32 l = strlen(d); if (l + strlen(n) > 180) return b[0] = 0, b; memcpy(b, d, l); if (l && b[l - 1] != '/') b[l++] = '/'; memcpy(b + l, n, strlen(n) + 1); return b; }
static char *size_(char *b, u32 n) { if (n < 1024) return fmt(b, "%d B", n); if (n < 1024 * 1024) return fmt(b, "%d.%d KB", n >> 10, (n & 1023) * 10 >> 10); return fmt(b, "%d.%d MB", n >> 20, (n >> 10 & 1023) * 10 >> 10); }
static int picture(const char *n) { return ends(n, ".pgm") || ends(n, ".ppm") || ends(n, ".pnm"); }
static int program(const char *n);
static const char *last_(const char *p) { const char *q = p; for (; *p; p++) if (*p == '/' && p[1]) q = p + 1; return q; }
/* ---- Files ---- */
#define NF 120
struct files { char dir[184], src[184], ask[44]; u32 made; int room, n, sel, top, sure, many; u8 asking, move; u32 size[NF]; u16 at[NF]; u8 type[NF]; char pool[4096 - 368 - 44 - 36 - NF * 7]; };	/* made: when the folder was changed last; src: what was copied or cut; asking: 1 a new folder, 2 another name, 3 a new file */
_Static_assert(sizeof(struct files) <= 4096, "one page");
#define F(w) ((struct files *)(w)->data)
static const char *const place[] = { "/root", "Home", "/usr/share/examples", "Examples", "/etc", "Settings", "/tmp", "Temporary", "/data", "Flash disk", "/", "Everything" };
#define SIDEW 16
static void fread_(struct win *w, const char *dir, const char *want)
{
	struct files *t = F(w); char name[NAMELEN], p[256]; u32 k = 0; int pass; struct stat64 st; if (dir != t->dir) memcpy(t->dir, dir, strlen(dir) + 1); t->n = t->sel = t->top = t->sure = t->many = 0; t->made = sys(NR_stat64, dir, &st) < 0 ? 0 : st.mt;
	{ struct { u32 type, bs; u64 blocks, bfree, bavail, files, ffree; u32 x[12]; } s; t->room = sys(NR_statfs64, dir, 88, &s) >= 0 && s.blocks && s.bfree && s.bs >= 512 ? (int)(((u32)s.bavail >> 1) * (s.bs >> 9)) : -1; }	/* in KB; -1: nothing can be written here */
	for (pass = 0; pass < 2; pass++) { name[0] = 0; while (nextname(t->dir, NULL, name, name) == 1) { u32 l = strlen(name) + 1; if (!*join(p, t->dir, name) || sys(NR_stat64, p, &st) < 0) st.mode = 0, st.size = 0; if ((ISDIR(st.mode) ? 0 : 1) != pass) continue; if (t->n == NF || k + l > sizeof t->pool) { t->many = 1; return; } if (want && !strcmp(want, name)) t->sel = t->n; t->type[t->n] = ISDIR(st.mode) ? 1 : ISREG(st.mode) ? 0 : 2; t->size[t->n] = st.size; t->at[t->n++] = k; memcpy(t->pool + k, name, l); k += l; } }
	{ char b[36]; const char *q = last_(t->dir); u32 l; for (pass = 0; pass < 6; pass++) if (!strcmp(place[2 * pass], t->dir)) q = place[2 * pass + 1]; l = strlen(q); if (l > 34) l = 34; memcpy(b, q, l); b[l] = 0; retitle(w, b); }
}
static int fopen_(struct win *w, const char *arg) { if (!(w->data = get(4096))) return -1; fread_(w, arg ? arg : "/root", NULL); return 0; }
static void fdraw(struct win *w, int x, int y, int cw, int ch)
{
	struct files *t = F(w); int i, j, side = cw >= 48 ? SIDEW : 0, lx = x + side, lw = cw - side, rows = ch - 4; char b[60]; const char *q; back(x, y, cw, ch);
	if (side) { fill(x, y, side, ch, SIDE); for (i = 0; i < 6; i++) { int on = !strcmp(place[2 * i], t->dir); if (on) fill(x + 1, y + 1 + i, side - 2, 1, SELECT); text(x + 2, y + 1 + i, place[2 * i + 1], on ? SELTEXT | B : TEXT, -1, side - 3); zone_(10 + i, x, y + 1 + i, side, 1); } }
	i = lx + 1; i += btn(1, i, y, "\xe2\x86\x91", 0); { int l = strlen(t->dir), room = lw - 6; text(i, y, l > room ? t->dir + l - room : t->dir, DIM, -1, room > 0 ? room : 0); } i = lx + 1; { static const char *const b[] = { "New", "Folder", "Copy", "Cut", "Paste", "Rename", "Delete" }; int k; for (k = 0; k < 7 && i + (int)strlen(b[k]) + 2 < x + cw; k++) i += btn(2 + k, i, y + 1, b[k], k == 4 && t->src[0]); }
	if (t->sel < t->top) t->top = t->sel; if (t->sel >= t->top + rows) t->top = t->sel - rows + 1;
	for (i = 0; i < rows && t->top + i < t->n; i++) { int k = t->top + i, on = k == t->sel, ty = t->type[k], yy = y + 3 + i, fg = on ? SELTEXT : TEXT; const char *s = t->pool + t->at[k]; if (on) fill(lx + 1, yy, lw - 2, 1, SELECT); if (ty == 1) text(lx + 2, yy, "\xe2\x96\x84\xe2\x96\x86", AMBER, -1, 2); else put(lx + 2, yy, ty ? 0x25c7 : picture(s) ? 0x25e2 : ends(s, ".lyne") ? 0x25b6 : 0x25a4, ty ? DIM : picture(s) ? SKY : ends(s, ".lyne") ? ACCENT : DIM, -1);
		text(lx + 5, yy, s, fg | (ty == 1 ? B : 0), -1, lw - 18); if (!ty) { size_(b, t->size[k]); text(lx + lw - 2 - strlen(b), yy, b, on ? SELTEXT : DIM, -1, 11); } zone_(100 + k, lx, yy, lw, 1); }
	if (!t->n) text(lx + 5, y + 4, "Nothing here yet", DIM, -1, lw - 6);
	if (t->asking) { i = lx + 2; i += text(i, y + ch - 1, t->asking == 1 ? "New folder" : t->asking == 2 ? "New name" : "New file", TEXT | B, -1, 12) + 1; fill(i, y + ch - 1, x + cw - i - 1, 1, FIELD); q = t->ask; j = strlen(q); if (j > x + cw - i - 4) q += j - (x + cw - i - 4); i += text(i + 1, y + ch - 1, q, TEXT, FIELD, 44) + 1; if (focused() == w) curx = i, cury = y + ch - 1; }
	else { text(lx + 2, y + ch - 1, fmt(b, "%d item%s%s", t->n, t->n == 1 ? "" : "s", t->many ? ", more do not fit" : ""), DIM, -1, lw - 3); if (t->room >= 0 && lw > 44) { j = strlen(fmt(b, "%d KB free here", t->room)); text(lx + lw - 2 - j, y + ch - 1, b, DIM, -1, j); } }
}
static void fgo(struct win *w, int edit)
{
	struct files *t = F(w); char p[256]; const char *n; if (t->sel >= t->n) return; n = t->pool + t->at[t->sel]; if (!*join(p, t->dir, n)) return;
	if (t->type[t->sel] == 1) { fread_(w, p, NULL); redraw(w); } else if (t->type[t->sel]) say("This is a device, not a file."); else if (!edit && strlen(p) < 50 && !strchr(p, '\'') && (ends(n, ".tgz") || ends(n, ".tar") || ends(n, ".tar.gz") || ends(n, ".zip"))) { char c[80]; term_run(fmt(c, "%s '%s' | less", ends(n, ".zip") ? "unzip -l" : "tar tvf", p), n); } else launch(picture(n) && !edit ? APP_PICS : (ends(n, ".html") || ends(n, ".htm")) && !edit ? APP_WEB : program(n) && !edit ? APP_CODE : APP_EDIT, p);
}
static void fup(struct win *w) { struct files *t = F(w); char p[184], *q; const char *l; if (!t->dir[1]) return; memcpy(p, t->dir, 184); l = last_(t->dir); q = p + (l - t->dir); { char name[NAMELEN]; u32 n = strlen(q); if (n > 63) n = 63; memcpy(name, q, n); name[n] = 0; if (q > p + 1) q--; *q = 0; fread_(w, p, name); } redraw(w); }
static int quietly(const char *a, const char *b, const char *c, const char *d)	/* runs a command without a word; 0 when it went well */
{
	const char *v[5] = { a, b, c, d, NULL }; char path[24]; int pid, st = -1; fmt(path, "/bin/%s", a);
	if (!(pid = vfork())) { int n = sys(NR_open, "/dev/null", 2, 0); if (n >= 0) sys(NR_dup2, n, 0), sys(NR_dup2, n, 1), sys(NR_dup2, n, 2); sys(NR_execve, path, v, environ); sys(NR_exit, 127); } if (pid < 0) return -1; while (sys(NR_wait4, pid, &st, 0, 0) == -4) ; return st;
}
static void fask(struct win *w, int what) { struct files *t = F(w); t->ask[0] = 0; if (what == 2) { const char *n = t->pool + t->at[t->sel]; if (t->sel >= t->n) return; if (strlen(n) > 42) { say("This name is too long to change it here."); return; } memcpy(t->ask, n, strlen(n) + 1); } t->asking = what; redraw(w); }
static void fdone(struct win *w)	/* a name was typed */
{
	struct files *t = F(w); char p[256], o[256], n[44]; int what = t->asking; struct stat64 st; long r; t->asking = 0; redraw(w); memcpy(n, t->ask, 44); if (!n[0]) return; if (strchr(n, '/')) { say("A name has no / in it."); return; } if (!*join(p, t->dir, n)) return;
	if (what == 2 && !strcmp(n, t->pool + t->at[t->sel])) return; if (sys(NR_stat64, p, &st) >= 0) { say("There is something with this name already."); return; }
	if (what == 1) r = sys(NR_mkdir, p, 0755); else if (what == 2) { join(o, t->dir, t->pool + t->at[t->sel]); r = sys(NR_rename, o, p); } else if ((r = sys(NR_open, p, 1 | 0100 | 0200, 0644)) >= 0) sys(NR_close, r); if (r < 0) { say("This place cannot be written."); return; } fread_(w, t->dir, n); redraw(w); if (what == 3) launch(program(n) ? APP_CODE : APP_EDIT, p);
}
static void ftake(struct win *w, int move) { struct files *t = F(w); char m[80], s[40]; const char *n = t->pool + t->at[t->sel]; if (t->sel >= t->n || !*join(t->src, t->dir, n)) return; t->move = move; { u32 l = strlen(n); if (l > 39) l = 39; memcpy(s, n, l); s[l] = 0; } say(fmt(m, "%s: go to a folder and paste it.", s)); redraw(w); }
static void fput(struct win *w)	/* keeps what is there: the new one gets a -2 */
{
	struct files *t = F(w); char p[256], n[NAMELEN + 8]; const char *o = last_(t->src), *dot; u32 l = strlen(t->src), k; int i; struct stat64 st; if (!t->src[0]) { say("Copy or cut something first."); return; } if (!strncmp(t->dir, t->src, l) && (!t->dir[l] || t->dir[l] == '/')) { say("A folder cannot be put into itself."); return; }
	if (!*join(p, t->dir, o)) return; if (t->move && !strcmp(p, t->src)) return; for (dot = o + strlen(o), k = strlen(o); k > 1; k--) if (o[k - 1] == '.') { dot = o + k - 1; break; } memcpy(n, o, strlen(o) + 1);
	for (i = 2; sys(NR_stat64, p, &st) >= 0; i++) { if (i > 99 || strlen(o) > NAMELEN - 6) { say("This name is too long for a copy beside it."); return; } k = dot - o; memcpy(n, o, k); fmt(n + k, "-%d%s", i, dot); join(p, t->dir, n); }
	i = t->move ? quietly("mv", t->src, p, NULL) : quietly("cp", "-r", t->src, p); say(i ? "It did not work: is there room, and can this place be written?" : t->move ? "Moved." : "Copied."); if (t->move && !i) t->src[0] = 0; fread_(w, t->dir, n); redraw(w);
}
static void fdel(struct win *w)
{
	struct files *t = F(w); char p[256], m[80]; int k = t->sel; long r; if (k >= t->n) return; if (!t->sure) { char s[40]; const char *q = t->pool + t->at[k]; u32 l = strlen(q); if (l > 39) l = 39; memcpy(s, q, l); s[l] = 0; say(fmt(m, "Delete %s? Once more to confirm.", s)); t->sure = 1; return; }
	join(p, t->dir, t->pool + t->at[k]); r = t->sure == 2 ? quietly("rm", "-r", p, NULL) : t->type[k] == 1 ? sys(NR_rmdir, p) : sys(NR_unlink, p); if (r == -39) { say("This folder is not empty. Once more deletes it with all that is in it."); t->sure = 2; return; } say(r ? "It cannot be deleted." : "Deleted."); fread_(w, t->dir, NULL); t->sel = k < t->n ? k : t->n ? t->n - 1 : 0; redraw(w);
}
static void fkey(struct win *w, int k)
{
	struct files *t = F(w); int page = w->h - 6; if (t->asking) { u32 n = strlen(t->ask); if (k == 27) t->asking = 0; else if (k == '\r') { fdone(w); return; } else if ((k == 127 || k == 8) && n) t->ask[n - 1] = 0; else if (k == 21) t->ask[0] = 0; else if (k >= 32 && k < 127 && n < 42) t->ask[n] = k, t->ask[n + 1] = 0; redraw(w); return; } if (k != K_DEL && k != 'd') t->sure = 0; switch (k) { case K_UP: t->sel--; break; case K_DOWN: t->sel++; break; case K_PGUP: t->sel -= page; break; case K_PGDN: t->sel += page; break; case K_HOME: t->sel = 0; break; case K_END: t->sel = t->n; break; case '\r': case K_RIGHT: fgo(w, 0); return; case 127: case 8: case K_LEFT: fup(w); return; case 'e': fgo(w, 1); return; case 't': { char c[80]; if (strlen(t->dir) > 60 || strchr(t->dir, '\'')) return; term_run(fmt(c, "cd '%s'; exec sh", t->dir), last_(t->dir)); return; } case 'n': fask(w, 3); return; case 'f': fask(w, 1); return; case 'r': fask(w, 2); return; case 3: case 'c': ftake(w, 0); return; case 24: case 'x': ftake(w, 1); return; case 22: case 'v': case 'p': fput(w); return; case 'd': case K_DEL: fdel(w); return; case '.': fread_(w, t->dir, NULL); break;
	case 9: { int i; for (i = 0; i < 6 && strcmp(place[2 * i], t->dir); i++) ; fread_(w, place[2 * ((i + 1) % 6)], NULL); } break; default: return; } if (t->sel >= t->n) t->sel = t->n - 1; if (t->sel < 0) t->sel = 0; redraw(w);
}
static void fmouse(struct win *w, int what, int x, int y)
{
	int h; if (what == WHEELUP || what == WHEELDOWN) { int i; if (!F(w)->asking) for (i = 0; i < 3; i++) fkey(w, what == WHEELUP ? K_UP : K_DOWN); return; } if (what != DOWN && what != TWICE) return; h = probe(w, x, y); if (h != 8) F(w)->sure = 0; F(w)->asking = 0;
	if (h == 1) fup(w); else if (h == 2) fask(w, 3); else if (h == 3) fask(w, 1); else if (h == 4 || h == 5) ftake(w, h - 4); else if (h == 6) fput(w); else if (h == 7) fask(w, 2); else if (h == 8) fdel(w); else if (h >= 100) { F(w)->sel = h - 100; if (what == TWICE) fgo(w, 0); redraw(w); } else if (h >= 10) fread_(w, place[2 * (h - 10)], NULL), redraw(w);
}
static void ftick(struct win *w)	/* somebody else has made or removed something here */
{
	struct files *t = F(w); struct stat64 st; char name[NAMELEN] = ""; int top = t->top, sel = t->sel; if (t->asking || t->sure || sys(NR_stat64, t->dir, &st) < 0 || st.mt == t->made) return;
	if (sel < t->n) memcpy(name, t->pool + t->at[sel], strlen(t->pool + t->at[sel]) + 1); fread_(w, t->dir, name); if (t->n && !t->sel && sel) t->sel = sel < t->n ? sel : t->n - 1; t->top = top < t->n ? top : 0; redraw(w);
}
static void one_page(struct win *w) { giveback(w->data, 4096); }
const struct app app_files = { "Files", 74, 20, fopen_, fdraw, fkey, fmouse, ftick, one_page };
/* ---- Editor: one buffer, at most 32 KB ---- */
#define EMAX 32768
struct more; struct edit { char path[184], ask[64]; struct more *m; char *b; u32 n, room, cur, mark, top, want; int left, asking, follow, err, mod; char why[80]; };	/* err: the line that a compiler complained about */
#define E(w) ((struct edit *)(w)->data)
static char *clipb; static u32 clipn;	/* what was copied last */
void clip_put(const char *b, u32 n) { giveback(clipb, clipn); clipn = 0; if ((clipb = get(n))) memcpy(clipb, b, clipn = n); }
u32 clip_get(const char **b) { *b = clipb; return clipn; }
static u32 bol(struct edit *e, u32 p) { while (p && e->b[p - 1] != '\n') p--; return p; }
static u32 eol(struct edit *e, u32 p) { while (p < e->n && e->b[p] != '\n') p++; return p; }
static u32 col(struct edit *e, u32 from, u32 p) { u32 c = 0; for (; from < p; from++) if (e->b[from] == '\t') c = (c | 3) + 1; else c += (e->b[from] & 0xc0) != 0x80; return c; }
static u32 at_col(struct edit *e, u32 from, u32 want) { u32 c = 0; while (from < e->n && e->b[from] != '\n') { u32 d = e->b[from] == '\t' ? (c | 3) + 1 : c + 1; if (d > want) break; c = d; from++; while (from < e->n && (e->b[from] & 0xc0) == 0x80) from++; } return from; }
static int number(struct edit *e, u32 p) { int n = 1; u32 i; for (i = 0; i < p; i++) n += e->b[i] == '\n'; return n; }
static int grow(struct edit *e, u32 more) { u32 r = (e->n + more + 1 + 4095) & ~4095u; char *b; if (r > EMAX) { say("32 KB is the limit here; nano takes more."); return 0; } if (r <= e->room) return 1; if (!(b = get(r))) { say("Not enough memory."); return 0; } memcpy(b, e->b, e->n); giveback(e->b, e->room); e->b = b; e->room = r; return 1; }
static void fresh(struct edit *e);
static int eload(struct win *w, const char *arg)	/* a file, or an empty text; the name stays empty when it cannot be read */
{
	struct edit *e = E(w); int fd; struct stat64 st; u32 i; struct more *m = e->m; memset(e, 0, sizeof *e); e->m = m; fresh(e); e->mark = ~0u; w->busy = 0;
	if (arg && strlen(arg) < 180 && (fd = sys(NR_open, arg, 0, 0)) >= 0) { long r = sys(NR_stat64, arg, &st); if (r >= 0 && st.size >= EMAX) say("Too large for this editor; nano takes more."), r = -1; else if (r >= 0 && !grow(e, st.size)) r = -1; if (r >= 0) while ((r = sys(NR_read, fd, e->b + e->n, e->room - 1 - e->n)) > 0) e->n += r; sys(NR_close, fd); for (i = 0; i < e->n; i++) if (!e->b[i]) { say("This file is not text."); r = -1; break; } if (r < 0) { giveback(e->b, e->room); e->b = NULL; e->n = e->room = 0; } else memcpy(e->path, arg, strlen(arg) + 1); }
	return e->b || grow(e, 1) ? 0 : -1;
}
static void room_(struct edit *e, void *at, void *end);
static int eopen(struct win *w, const char *arg) { if (!(w->data = get(4096))) return -1; room_(E(w), E(w) + 1, (char *)w->data + 4096); if (eload(w, arg) < 0) { giveback(w->data, 4096); return -1; } retitle(w, E(w)->path[0] ? last_(E(w)->path) : "Untitled"); return 0; }
static int word(const char *s, u32 n) { static const char k[] = " if else elif for forever stop except try raise record module while in def return every when repeat and or not print import from break continue true false True False None function then fi do done case esac echo int char const static struct void unsigned "; char b[14]; if (n > 11) return 0; b[0] = ' '; memcpy(b + 1, s, n); b[n + 1] = ' '; b[n + 2] = 0; return strstr(k, b) != NULL; }
static int letter(int c) { return (c | 32) >= 'a' && (c | 32) <= 'z' ? 1 : c == '_' || (c >= '0' && c <= '9'); }
#define GUT 5
static void sel_(struct edit *e, u32 *a, u32 *b) { if (e->mark == ~0u || e->mark == e->cur) *a = *b = 0; else if (e->mark < e->cur) *a = e->mark, *b = e->cur; else *a = e->cur, *b = e->mark; }
#include "write.h"
static void fresh(struct edit *e) { if (e->m) e->m->un = e->m->re = e->m->p.n = 0; }
static void room_(struct edit *e, void *at, void *end) { e->m = at; e->m->max = (char *)end - (char *)e->m->log; }
static void edraw(struct win *w, int x, int y, int cw, int ch)
{
	struct edit *e = E(w); int rows = ch - 1, i, vis = cw - GUT - 1, c, code; u32 p, a, z, lb = bol(e, e->cur); char s[60]; back(x, y, cw, ch);
	if (e->follow) { int k; e->follow = 0; if (e->cur < e->top) e->top = lb; else { u32 q = lb; for (k = 0; k < rows - 1 && q > e->top; k++) q = bol(e, q - 1); if (q > e->top) e->top = q; } c = col(e, lb, e->cur); if (c < e->left) e->left = c > 8 ? c - 8 : 0; if (c > e->left + vis - 1) e->left = c - vis + 8; }
	code = (!e->path[0] && w->app == APP_CODE) || ends(e->path, ".lyne") || ends(e->path, ".py") || ends(e->path, ".c") || ends(e->path, ".h") || ends(e->path, ".sh"); sel_(e, &a, &z); p = e->top; i = number(e, p); fill(x, y + 1, GUT - 1, rows, SIDE);
	for (c = 0; c < rows && (p < e->n || p == 0 || e->b[p - 1] == '\n'); c++, i++) {
		int cc = 0, colour = TEXT, str = 0, com = 0; u32 q = p, wend = 0; if (p > e->n) break; fmt(s, "%3d", i); if (i == e->err) fill(x, y + 1 + c, cw, 1, FIELD), fill(x, y + 1 + c, GUT - 1, 1, ACCENT); text(x, y + 1 + c, s, i == e->err ? WHITE | B : p == lb ? ACCENT | B : DIM, -1, 4);
		while (q < e->n && e->b[q] != '\n') { const char *t = e->b + q; u32 u = *(u8 *)t; int len = u < 0xc0 ? 1 : u < 0xe0 ? 2 : u < 0xf0 ? 3 : 4, wide = u == '\t' ? ((cc | 3) + 1 - cc) : 1, in = q >= a && q < z, k;
			if (code && !com) { if (str) { colour = LEAF; if (str == -1) str = 0, colour = TEXT; if (str && *t == str && t[-1] != '\\') str = -1; } else if (*t == '#' && !ends(e->path, ".c") && !ends(e->path, ".h")) com = 1; else if (*t == '/' && q + 1 < e->n && t[1] == '/' && (ends(e->path, ".c") || ends(e->path, ".h"))) com = 1; if (!str && !com) { if (*t == '"' || *t == '\'') str = *t, colour = LEAF; else if (q >= wend) { colour = TEXT; if (letter(*t)) { u32 m = 0; while (q + m < e->n && letter(t[m])) m++; wend = q + m; colour = *t >= '0' && *t <= '9' ? AMBER : word(t, m) ? ACCENT | B : TEXT; } } } if (com) colour = DIM; }
			if (cc >= e->left && cc - e->left + wide <= vis) { int X = x + GUT + cc - e->left; if (in) for (k = 0; k < wide; k++) put(X + k, y + 1 + c, ' ', TEXT, SELECT); if (u != '\t') { char one[5]; for (k = 0; k < len && q + k < e->n; k++) one[k] = t[k]; one[k] = 0; text(X, y + 1 + c, one, in ? SELTEXT : colour, in ? SELECT : -1, 1); } } cc += wide; q += len; }
		p = q + 1; if (q >= e->n) break; }
	fill(x, y, cw, 1, SIDE); if (e->asking > 1) dprompt(w, x, y, cw); else if (e->asking) { i = text(x + 1, y, "Save as ", TEXT | B, SIDE, 9); fill(x + 1 + i, y, cw - i - 2, 1, FIELD); i += text(x + 2 + i, y, e->ask, TEXT, FIELD, cw - i - 4); if (focused() == w) curx = x + 2 + i, cury = y; }
	else { i = x + 1; i += btn(1, i, y, "Save", w->busy); if (!nested && (ends(e->path, ".lyne") || ends(e->path, ".sh") || ends(e->path, ".py") || ends(e->path, ".c"))) i += btn(2, i, y, "Run", 0); if (cw > 44) i += btn(3, i, y, "Copy", 0), i += btn(4, i, y, "Paste", 0); if (cw > 60) i += btn(9, i, y, "Find", 0); c = col(e, lb, e->cur); fmt(s, "Line %d, column %d", number(e, e->cur), c + 1); if ((int)strlen(s) < x + cw - i - 1) text(x + cw - 1 - strlen(s), y, s, DIM, SIDE, 30);
		if (focused() == w) { u32 q = e->top; int r = 0; while (q < lb && r < rows) { q = eol(e, q) + 1; r++; } if (q == lb && r < rows && lb >= e->top && c >= e->left && c - e->left < vis + 1) curx = x + GUT + c - e->left, cury = y + 1 + r; dpop(w, x, y, cw, ch); } }
}
static void save(struct win *w)
{
	struct edit *e = E(w); char t[200]; int fd; u32 k = 0; long r = 0; if (!e->path[0] || !strncmp(e->path, "/usr/", 5)) { const char *q = e->path[0] ? last_(e->path) : ""; e->asking = 1; if (strlen(q) < 50) fmt(e->ask, "/root/%s", q); return; } if (e->n && e->b[e->n - 1] != '\n' && grow(e, 1)) e->b[e->n++] = '\n'; fmt(t, "%s~", e->path); { struct stat64 st; u32 mode = sys(NR_stat64, e->path, &st) >= 0 ? st.mode & 0777 : 0644; fd = sys(NR_open, t, 1 | 0100 | 01000, mode); }	/* written beside it first: an interrupted save loses nothing */
	if (fd < 0) { say("This place cannot be written."); return; } while (k < e->n && (r = sys(NR_write, fd, e->b + k, e->n - k)) > 0) k += r; sys(NR_close, fd); if (k < e->n || sys(NR_rename, t, e->path) < 0) { sys(NR_unlink, t); say("Not saved: the disk is full or cannot be written."); return; } w->busy = 0; e->err = 0; if (w->app != APP_NOTES) say("Saved.");
}
static int how(char *c, const char *p) { if (strlen(p) > 48) { say("The path is too long to run it from here."); return 0; } fmt(c, ends(p, ".sh") ? "sh %s" : ends(p, ".c") ? "cc %s -o /tmp/run && /tmp/run" : "picolyne %s", p); return 1; }
static void erun(struct win *w) { struct edit *e = E(w); char c[80]; if (w->busy) save(w); if (w->busy || !e->path[0]) return; if (!how(c, e->path)) return; term_run(c, last_(e->path)); }
static void copy_(struct win *w, int del) { struct edit *e = E(w); u32 a, z; sel_(e, &a, &z); if (!z) { a = bol(e, e->cur); z = eol(e, e->cur); if (z < e->n) z++; } if (z == a) return; clip_put(e->b + a, z - a); if (del && clipb) cut_(w, a, z); }
static int lynish(struct win *w) { const char *p = E(w)->path; return *p ? ends(p, ".lyne") || ends(p, ".py") : w->app == APP_CODE; }
static void ekey(struct win *w, int k)
{
	struct edit *e = E(w); u32 lb = bol(e, e->cur), n = strlen(e->ask), a, z, old = e->cur; int i, base = k & 0x1ffff, keep = 0, page = w->h - 3, again = 0; struct pop *pop = &e->m->p; if (e->asking > 1) { prompt(w, k); return; }
	if (pop->n) { redraw(w); if (k == K_UP || k == K_DOWN) { pop->sel = (pop->sel + (k == K_UP ? pop->n - 1 : 1)) % pop->n; return; } if (k == 9 || k == '\r') { take(w); return; } pop->n = 0; if (k == 27) return; again = (k < 128 && letter(k)) || k == 127 || k == 8; }
	if (e->asking) { if (k == 27) e->asking = 0; else if (k == '\r') { if (n && e->ask[n - 1] != '/') { memcpy(e->path, e->ask, n + 1); e->asking = 0; retitle(w, last_(e->path)); save(w); } } else if (k == 127 || k == 8) { if (n) e->ask[n - 1] = 0; } else if (k >= 32 && k < 127 && n < 60) e->ask[n] = k, e->ask[n + 1] = 0; redraw(w); return; }
	if (base != K_UP && base != K_DOWN && base != K_PGUP && base != K_PGDN) e->want = ~0u; else if (e->want == ~0u) e->want = col(e, lb, e->cur); sel_(e, &a, &z);
	switch (base) {
	case 26: undo(w); return; case 6: ask_find(w); return; case 7: if (!e->m->find[0]) ask_find(w); else if (!seek(w, e->cur, 1)) say("Not found."); redraw(w); return; case 12: e->asking = 4; e->ask[0] = 0; redraw(w); return; case 31: block(w, 2); return; case K_BTAB: block(w, 1); return; case 4: case K_F12: define(w); return; case 0: complete(w); redraw(w); return;
	case K_LEFT: if (e->cur) do e->cur--; while (e->cur && (e->b[e->cur] & 0xc0) == 0x80); if (k & K_CTRL) while (e->cur && !(letter(e->b[e->cur]) && !letter(e->b[e->cur - 1]))) e->cur--; break; case K_RIGHT: if (e->cur < e->n) do e->cur++; while (e->cur < e->n && (e->b[e->cur] & 0xc0) == 0x80); if (k & K_CTRL) while (e->cur < e->n && !(letter(e->b[e->cur - 1]) && !letter(e->b[e->cur]))) e->cur++; break;
	case K_UP: case K_PGUP: for (i = base == K_UP ? 1 : page; i && lb; i--) lb = bol(e, lb - 1); e->cur = at_col(e, lb, e->want); break; case K_DOWN: case K_PGDN: for (i = base == K_DOWN ? 1 : page; i; i--) { u32 q = eol(e, lb); if (q >= e->n) break; lb = q + 1; } e->cur = at_col(e, lb, e->want); break;
	case K_HOME: { u32 q = lb; while (q < e->n && (e->b[q] == ' ' || e->b[q] == '\t')) q++; e->cur = k & K_CTRL ? 0 : e->cur == q ? lb : q; break; } case K_END: e->cur = k & K_CTRL ? e->n : eol(e, e->cur); break; case 1: e->mark = 0; e->cur = e->n; keep = 1; break;
	case 19: save(w); redraw(w); return; case 18: erun(w); return; case 3: copy_(w, 0); return; case 24: copy_(w, 1); break; case 22: case K_INS: if (base == K_INS && !(k & K_SHIFT)) return; if (clipb) ins(w, clipb, clipn); break; case 25: redo(w); return;
	case 127: case 8: if (z) cut_(w, a, z); else if (e->cur) { u32 q = e->cur; do q--; while (q && (e->b[q] & 0xc0) == 0x80); if (e->cur - lb >= 4 && !((e->cur - lb) & 3) && !strncmp(e->b + e->cur - 4, "    ", 4)) q = e->cur - 4; cut_(w, q, e->cur); } break; case K_DEL: if (z) cut_(w, a, z); else if (e->cur < e->n) { u32 q = e->cur; do q++; while (q < e->n && (e->b[q] & 0xc0) == 0x80); cut_(w, e->cur, q); } break;
	case '\r': { char s[42]; u32 q = 1; s[0] = '\n'; if (!pasting) { while (lb < old && q < 36 && e->b[lb] == ' ') s[q++] = ' ', lb++; if (old && e->b[old - 1] == ':' && lynish(w)) memcpy(s + q, "    ", 4), q += 4; } ins(w, s, q); break; } case 9: if (z) { block(w, 0); return; } if (!pasting && e->cur && (letter(e->b[e->cur - 1]) || e->b[e->cur - 1] == '.') && complete(w)) { if (pop->n == 1) take(w); redraw(w); return; } if (lynish(w)) ins(w, "    ", 4); else ins(w, "\t", 1); break; case 27: break;
	default: if (k & (K_ALT | K_CTRL) || base >= 0x10000 || base < 32) return; { char s[4]; n = 0; if (base < 128) s[n++] = base; else if (base < 2048) s[n++] = 192 | base >> 6, s[n++] = 128 | (base & 63); else s[n++] = 224 | base >> 12, s[n++] = 128 | (base >> 6 & 63), s[n++] = 128 | (base & 63); ins(w, s, n); } }
	if (base >= K_UP && base <= K_PGDN) { if (k & K_SHIFT) { if (e->mark == ~0u) e->mark = old; } else if (!keep) e->mark = ~0u; } if (again) complete(w); e->follow = 1; redraw(w);
}
static void emouse(struct win *w, int what, int x, int y)
{
	struct edit *e = E(w); int h; u32 p, r; if (what == WHEELUP || what == WHEELDOWN) { for (h = 0; h < 3; h++) if (what == WHEELUP) { if (e->top) e->top = bol(e, e->top - 1); } else { p = eol(e, e->top); if (p < e->n) e->top = p + 1; } redraw(w); return; }
	if (y < 1 && what == DOWN) { h = probe(w, x, y); if (h == 1) ekey(w, 19); else if (h == 2) erun(w); else if (h == 3) copy_(w, 0); else if (h == 4) ekey(w, 22); else if (h == 9) ask_find(w); return; } if (what == DOWN) e->m->p.n = e->asking = 0; if (what == UP) { if (e->mark == e->cur) e->mark = ~0u; return; } if (y < 1) y = 1;
	for (p = e->top, r = y - 1; r; r--) { u32 q = eol(e, p); if (q >= e->n) break; p = q + 1; } x -= GUT; p = at_col(e, p, (x < 0 ? 0 : x) + e->left); if (what == DOWN) e->mark = p; else if (what == TWICE) { e->mark = p; while (e->mark && letter(e->b[e->mark - 1])) e->mark--; while (p < e->n && letter(e->b[p])) p++; } e->cur = p; e->want = ~0u; e->follow = what == MOVE; redraw(w);
}
static void eclose(struct win *w) { giveback(E(w)->b, E(w)->room); giveback(w->data, 4096); }
const struct app app_edit = { "Editor", 72, 20, eopen, edraw, ekey, emouse, NULL, eclose };
/* ---- Monitor ---- */
#define HN 128
struct mon { u8 v[3][HN]; int n, np, top, sel, sure, at, rows, follow; struct { int pid; u32 t, d, kb; char name[20]; } p[24]; };	/* sel: the number of the program that is chosen; sure: Stop was pressed once for it */
#define M(w) ((struct mon *)(w)->data)
static void mtick(struct win *w)
{
	struct mon *m = M(w); int i, j; char name[NAMELEN], b[400], path[40]; if (m->n == HN) { for (i = 0; i < 3; i++) memmove(m->v[i], m->v[i] + 1, HN - 1); m->n--; } m->v[0][m->n] = f.cpu; m->v[1][m->n] = f.total > 0 ? f.mem * 100 / f.total : 0; m->v[2][m->n++] = f.temp < 0 ? 0 : f.temp > 100 ? 100 : f.temp;
	if (m->n % 3 == 1) { name[0] = 0; for (i = 0; i < m->np; i++) m->p[i].d |= 1u << 31; while (nextname("/proc", NULL, name, name) == 1) { int pid; const char *q; long n; u32 t, k; if (name[0] < '0' || name[0] > '9') continue; pid = num(name, NULL); fmt(path, "/proc/%s/stat", name); if ((n = load(path, b, sizeof b - 1)) <= 0) continue; b[n] = 0; for (q = b + n; q > b && *q != ')'; q--) ; if (q + 2 < b + n && q[2] == 'Z') continue;	/* it has ended, its shell has not looked yet */
		{ const char *s = strchr(b, '('); char nm[20]; k = 0; if (!s) continue; for (s++; s < q && k < 19; s++) nm[k++] = *s; nm[k] = 0; for (t = 0, k = 0, q += 2; *q && k < 21; k++) { if (k == 11 || k == 12) t += num(q, NULL); while (*q && *q != ' ') q++; if (*q) q++; }
			{ u32 vs = 0; char sm[80]; const char *z = sm; fmt(path, "/proc/%s/statm", name); if ((n = load(path, sm, 79)) > 0) { sm[n] = 0; for (k = 0; k < 5; k++) { while (*z && *z != ' ') z++; if (*z) z++; } vs = num(z, NULL) << 12; } for (i = 0; i < m->np && m->p[i].pid != pid; i++) ; if (i == m->np) { if (m->np == 24) continue; m->np++; m->p[i].t = t; } m->p[i].pid = pid; m->p[i].d = t - m->p[i].t; m->p[i].t = t; m->p[i].kb = vs >> 10; memcpy(m->p[i].name, nm, 20); } } }
		for (i = j = 0; i < m->np; i++) if (!(m->p[i].d >> 31)) m->p[j++] = m->p[i]; m->np = j; for (i = 1; i < m->np; i++) for (j = i; j && (m->p[j].d > m->p[j - 1].d || (m->p[j].d == m->p[j - 1].d && m->p[j].kb > m->p[j - 1].kb)); j--) { __typeof__(m->p[0]) x = m->p[j]; m->p[j] = m->p[j - 1]; m->p[j - 1] = x; } }
	redraw(w);
}
static int mat(struct mon *m) { int i; for (i = 0; i < m->np; i++) if (m->p[i].pid == m->sel) return i; return -1; }
static void mstop(struct win *w)	/* the first time politely, then for good */
{
	struct mon *m = M(w); char b[60]; int i = mat(m), r; if (i < 0) { say("Choose a program with the arrows or the mouse first."); return; } if (m->sel == 1 || !m->p[i].kb || m->sel == sys(NR_getpid)) { say("The system and this desktop need it."); return; }
	if (m->sure != m->sel) { m->sure = m->sel; say(fmt(b, "Stop %s? Once more to confirm.", m->p[i].name)); return; } r = sys(NR_kill, m->sel, m->at == m->sel ? 9 : 15); m->at = m->sel; m->sure = 0; say(r < 0 ? "It cannot be stopped: it belongs to somebody else, or has ended." : "It was told to stop."); redraw(w);
}
static int mopen(struct win *w, const char *a) { (void)a; if (!(w->data = get(4096))) return -1; mtick(w); return 0; }
static void graph(int x, int y, int w, int h, u8 *v, int n, int colour, int lo, int hi)
{ int i, j; for (i = 0; i < w; i++) { int k = n - w + i, e; if (k < 0) { put(x + i, y + h - 1, 0x2581, FIELD, -1); continue; } e = (v[k] - lo) * h * 8 / (hi - lo); if (e < 1) e = 1; if (e > h * 8) e = h * 8; for (j = 0; j < h && e > 0; j++, e -= 8) put(x + i, y + h - 1 - j, e >= 8 ? 0x2588 : 0x2580 + e, colour, -1); } }
static void mdraw(struct win *w, int x, int y, int cw, int ch)
{
	struct mon *m = M(w); int i, gh = ch > 15 ? 5 : ch > 11 ? 3 : 2, c = (cw - 4) / 3, last = m->n - 1, k; char b[40]; static const char *const s[] = { "Processor", "Memory", "Temperature" }; static const u8 cl[] = { ACCENT, LEAF, AMBER }; back(x, y, cw, ch);
	for (i = 0; i < 3; i++) { int X = x + 1 + i * (c + 1); fill(X, y + 1, c, gh + 3, SIDE); text(X + 1, y + 1, s[i], DIM, SIDE, c - 2); if (i == 1) fmt(b, "%d of %d KB", f.mem, f.total); else fmt(b, i ? "%d \xc2\xb0""C" : "%d %%", m->v[i][last]); if (i == 1 && c < 17) fmt(b, "%d %%", m->v[1][last]); text(X + 1, y + 2, b, TEXT | B, SIDE, c - 2); graph(X + 1, y + 3, c - 2, gh, m->v[i], m->n, cl[i], i == 2 ? 15 : 0, i == 2 ? 75 : 100); }
	i = y + gh + 5; text(x + 2, i, "Program", DIM, -1, 16); btn(1, x + 11, i, "Stop", 0); text(x + cw - 27, i, "Number   Memory   Time s", DIM, -1, 26); m->rows = ch - gh - 6; k = mat(m); if (m->follow && k >= 0) { if (k < m->top) m->top = k; if (k >= m->top + m->rows) m->top = k - m->rows + 1; } m->follow = 0; if (m->top > m->np - m->rows) m->top = m->np - m->rows; if (m->top < 0) m->top = 0;
	for (i++; i < y + ch && i - (y + gh + 6) + m->top < m->np; i++) { int k = i - (y + gh + 6) + m->top, on = m->p[k].pid == m->sel; if (on) fill(x + 1, i, cw - 2, 1, SELECT); zone_(100 + k, x, i, cw, 1); put(x + 2, i, 0x25cf, m->p[k].d ? ACCENT : GREY, -1); text(x + 4, i, m->p[k].name, on ? SELTEXT | B : TEXT, -1, cw - 34); fmt(b, "%6d %5d KB %5d.%d", m->p[k].pid, m->p[k].kb, m->p[k].t / 100, m->p[k].t / 10 % 10); text(x + cw - 27, i, b, on ? SELTEXT : TEXT, -1, 26); }
}
static void nokey(struct win *w, int k) { if (k == 'q' || k == 27) shut(w); }
static void mkey(struct win *w, int k)
{
	struct mon *m = M(w); int i = mat(m); if (k == 's' || k == 'k' || k == K_DEL || k == '\r') { mstop(w); return; } m->sure = 0; if (k != K_UP && k != K_DOWN && k != K_PGUP && k != K_PGDN) { nokey(w, k); return; }
	i = i < 0 ? 0 : i + (k == K_UP ? -1 : k == K_DOWN ? 1 : k == K_PGUP ? -8 : 8); if (i >= m->np) i = m->np - 1; if (i < 0) i = 0; m->sel = m->p[i].pid; m->follow = 1; redraw(w);
}
static void mmouse(struct win *w, int what, int x, int y) { struct mon *m = M(w); int h; if (what == WHEELUP || what == WHEELDOWN) { m->top += what == WHEELUP ? -2 : 2; redraw(w); return; } if (what != DOWN && what != TWICE) return; h = probe(w, x, y); if (h == 1) mstop(w); else if (h >= 100) m->sel = m->p[h - 100].pid, m->sure = 0, redraw(w); }
const struct app app_mon = { "Monitor", 68, 20, mopen, mdraw, mkey, mmouse, mtick, one_page };
/* ---- Pins: the board, lying on its side ---- */
struct pins { int sel, led; u32 now, out; }; static const signed char edge[2][20] = { { -1, -1, -2, -3, -4, -5, 28, -2, 27, 26, -6, 22, -2, 21, 20, 19, 18, -2, 17, 16 }, { 0, 1, -2, 2, 3, 4, 5, -2, 6, 7, 8, 9, -2, 10, 11, 12, 13, -2, 14, 15 } };
#define P(w) ((struct pins *)(w)->data)
#include "../pinfun.h"
static u32 levels(void) { u32 i, v = 0; for (i = 0; i < 29; i++) v |= (u32)level(i) << i; return v; }
#ifdef ONPC
static u32 fake = 1 << 15 | 1 << 2; static u32 outs(void) { return fake; } static void drive(int p, int how) { if (how < 2) fake |= 1u << p; else fake &= ~(1u << p); }
#else
static u32 outs(void) { return R32(0xd0000030); }
static void drive(int p, int how)	/* 0 low, 1 high, 2 input, 3 pulled up, 4 pulled down */
{ if (how < 2) R32(0xd0000000 + (how ? 0x18 : 0x20)) = 1u << p; R32(0xd0000000 + (how < 2 ? 0x38 : 0x40)) = 1u << p; R32(0x40038004 + p * 4) = 0x52 | (how == 3 ? 8 : how == 4 ? 4 : 0); R32(0x40028004 + p * 8) = 5; }
#endif
static int popen_(struct win *w, const char *a) { (void)a; if (!(w->data = get(4096))) return -1; P(w)->sel = 15; P(w)->now = levels(); P(w)->out = outs(); return 0; }
static void pdraw(struct win *w, int x, int y, int cw, int ch)
{
	struct pins *t = P(w); int i, j, bx = x + (cw - 62) / 2, g = WALL + 11; char b[60]; back(x, y, cw, ch); if (bx < x) bx = x; fill(bx, y + 2, 62, 7, g);
	for (j = 0; j < 2; j++) for (i = 0; i < 20; i++) { int p = edge[j][i], X = bx + 1 + i * 3, Y = j ? y + 8 : y + 2, c = p >= 0 ? t->now >> p & 1 ? AMBER : INK : p == -2 ? GREY : p > -3 ? ACCENT : STEEL; const char *s = p < 0 ? &"5V\0Vs\0 -\0en\0""3V\0rf\0rn"[0] + (p == -1 ? i * 3 : p == -2 ? 6 : 3 - 3 * p - 3) : fmt(b, "%2d", p);
		if (p >= 0 && p == t->sel) fill(X, Y, 3, 1, SELECT); put(X + 1, Y, 0x25cf, c, -1); text(X, j ? Y + 1 : Y - 1, s, p == t->sel ? ACCENT | B : p >= 0 ? TEXT : DIM, -1, 3); if (p >= 0) zone_(100 + p, X, Y - 1, 3, 3); }
	fill(bx - (bx > x), y + 4, 4, 3, STEEL); fill(bx + 7, y + 5, 1, 1, t->led ? LEAF : INK); text(bx + 9, y + 5, t->led ? "light on" : "light off", WHITE, -1, 10); zone_(1, bx + 6, y + 5, 13, 1); fill(bx + 24, y + 4, 8, 3, INK); text(bx + 25, y + 5, "RP2350", WHITE | B, -1, 6); fill(bx + 46, y + 4, 11, 3, STEEL); text(bx + 48, y + 5, "Wi-Fi", INK | B, -1, 8);
	{ int k; char o[12]; for (k = 0; k < 40 && header[k] != t->sel; k++) ; fmt(b, "GP%d  %s, %s", t->sel, t->out >> t->sel & 1 ? "output" : "input", t->now >> t->sel & 1 ? "high" : "low"); i = bx + 1 + text(bx + 1, y + 11, b, TEXT | B, -1, 40); text(i + 3, y + 11, fmt(b, "number %d on the board", k + 1), DIM, -1, 30);
		for (i = bx + 1, k = 1; k < 13; k++) { if (k == 5) k = 11; func(o, t->sel, k); if (o[0]) i += text(i, y + 12, o, k == 1 ? BLUSH : k == 2 || k == 11 ? AMBER : k == 3 ? SKY : k == 4 ? LEAF : ACCENT, -1, 12) + 3; } } i = bx + 1; i += btn(2, i, y + 14, "High", t->out >> t->sel & t->now >> t->sel & 1); i += btn(3, i, y + 14, "Low", t->out >> t->sel & ~(t->now >> t->sel) & 1); i += btn(4, i, y + 14, "Input", 0); i += btn(5, i, y + 14, "Pull up", 0); i += btn(6, i, y + 14, "Pull down", 0); btn(1, i, y + 14, "Light", t->led);
	if (ch > 16) text(bx + 1, y + 16, "Arrows choose  Space turns over  i input  l light", DIM, -1, 60);
}
static void ptick(struct win *w) { u32 v = levels(), o = outs(); if (v != P(w)->now || o != P(w)->out) P(w)->now = v, P(w)->out = o, redraw(w); }
static void pdo(struct win *w, int h) { struct pins *t = P(w); if (h == 1) { t->led = !t->led; if (pico(t->led ? "led 1" : "led 0", NULL, 0) < 0) say("The light belongs to the radio chip, and that does not answer."); } else if (h >= 100) t->sel = h - 100; else if (h > 1) { drive(t->sel, h == 2 ? 1 : h == 3 ? 0 : h - 2); nap(1); } t->now = levels(); t->out = outs(); redraw(w); }
static void pkey(struct win *w, int k)
{ struct pins *t = P(w); int i = 0, j = 0; if (k == ' ' || k == '\r') { pdo(w, t->now >> t->sel & t->out >> t->sel & 1 ? 3 : 2); return; } if (k == 'l') { pdo(w, 1); return; } if (k == 'i') { pdo(w, 4); return; } if (k < K_UP || k > K_LEFT) { nokey(w, k); return; } for (j = 0; j < 2; j++) { for (i = 0; i < 20 && edge[j][i] != t->sel; i++) ; if (i < 20) break; } if (k == K_UP || k == K_DOWN) { j = k == K_DOWN; if (edge[j][i] < 0) i--; if (i < 0) i = 0; } do { if (k == K_LEFT) i = (i + 19) % 20; if (k == K_RIGHT) i = (i + 1) % 20; if (k < K_RIGHT && edge[j][i] < 0) i = (i + 1) % 20; } while (edge[j][i] < 0); pdo(w, 100 + edge[j][i]); }
static void pmouse(struct win *w, int what, int x, int y) { int h; if ((what == DOWN || what == TWICE) && (h = probe(w, x, y))) pdo(w, h); }
const struct app app_pins = { "Pins", 66, 19, popen_, pdraw, pkey, pmouse, ptick, one_page };
#include "plotwin.h"
/* ---- Pictures ---- */
int raspberry(int x, int y, int w, int h);
struct pic { char path[184]; int w, h, tw, th, fd, k, n, failed; u8 b[512]; u8 *d; u32 room; };
#define I(w) ((struct pic *)(w)->data)
static int ib(struct pic *p) { if (p->k == p->n) { p->n = sys(NR_read, p->fd, p->b, sizeof p->b); p->k = 0; if (p->n <= 0) { p->n = 0; return -1; } } return p->b[p->k++]; }
static int inum(struct pic *p) { int c = ib(p), v = 0; while (c == '#' || c == ' ' || c == '\n' || c == '\r' || c == '\t') { if (c == '#') while (c >= 0 && c != '\n') c = ib(p); c = ib(p); } if (c < '0' || c > '9') return -1; while (c >= '0' && c <= '9' && v < 100000) v = v * 10 + c - '0', c = ib(p); return v; }
static int q4(int v, int t) { static const u8 l[] = { 0, 95, 175, 255 }; int i = 0; while (i < 3 && v > l[i] + (l[i + 1] - l[i]) * t / 32) i++; return i; }
static int grey(int v, int t) { static const u8 l[] = { 0, 28, 68, 95, 135, 175, 208, 255 }, c[] = { CUBE, 60, 61, CUBE + 21, 62, CUBE + 42, 63, CUBE + 63 }; int i = 0; while (i < 7 && v > l[i] + (l[i + 1] - l[i]) * t / 32) i++; return c[i]; }
static void iload(struct win *w)	/* the picture made as small as the window, in 64 colours or 8 greys with a pattern of dots between them */
{
	static const u8 bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; struct pic *p = I(w); int cw = w->w, ch = (w->h - 2) * 2, kind, max, x, y, i, ty = 0; u32 *sum; giveback(p->d, p->room); p->d = NULL; p->failed = 0; if (!p->path[0]) return; p->failed = 1; p->k = p->n = 0; if ((p->fd = sys(NR_open, p->path, 0, 0)) < 0) return;
	kind = ib(p) == 'P' ? ib(p) - '0' : 0; p->w = inum(p); p->h = inum(p); max = inum(p); if ((kind != 2 && kind != 3 && kind != 5 && kind != 6) || p->w < 1 || p->h < 1 || max < 1 || max > 255 || p->w > 4096 || p->h > 4096) goto out;
	if (p->w * ch > p->h * cw) p->tw = cw, p->th = p->h * cw / p->w; else p->th = ch, p->tw = p->w * ch / p->h; if (p->tw > p->w) p->tw = p->w, p->th = p->h; if (p->th < 1) p->th = 1; if (p->tw < 1) p->tw = 1; p->room = p->tw * p->th + p->tw * 16; if (!(p->d = get(p->room))) goto out; sum = (u32 *)(p->d + ((p->tw * p->th + 3) & ~3)); if ((u8 *)(sum + p->tw * 4) > p->d + p->room) { giveback(p->d, p->room); p->room += 4; if (!(p->d = get(p->room))) goto out; sum = (u32 *)(p->d + ((p->tw * p->th + 3) & ~3)); }
	for (y = 0; y < p->h; y++) { for (x = 0; x < p->w; x++) { u32 *s = sum + x * p->tw / p->w * 4; int v = 0; for (i = 0; i < 3; i++) { if (!i || kind == 3 || kind == 6) v = kind > 4 ? ib(p) : inum(p); if (v < 0) v = 0; s[i] += v; } s[3]++; }
		if ((y + 1) * p->th / p->h != y * p->th / p->h) { for (x = 0; x < p->tw; x++) { u32 *s = sum + x * 4; int c = 0, t = bayer[(ty & 3) * 4 + (x & 3)] * 2 + 1, m = s[3] * max; for (i = 0; i < 3; i++) c = c * 4 + (m ? q4(s[i] * 255 / m, t) : 0); p->d[ty * p->tw + x] = kind == 3 || kind == 6 ? CUBE + c : grey(m ? s[0] * 255 / m : 0, t); } memset(sum, 0, p->tw * 16); ty++; } } p->failed = 0;
out:	sys(NR_close, p->fd);
}
static int iopen(struct win *w, const char *a) { if (!(w->data = get(4096))) return -1; if (a && strlen(a) < 184) { memcpy(I(w)->path, a, strlen(a) + 1); retitle(w, last_(a)); } iload(w); return 0; }
static void istep(struct win *w, int back_)	/* the next picture in the same directory */
{ struct pic *p = I(w); char dir[184], n[NAMELEN], before[NAMELEN], first[NAMELEN], *q; int cur = 0, got = 0; memcpy(dir, p->path[0] ? p->path : "/root/x", p->path[0] ? 184 : 8); q = dir + (last_(dir) - dir); { char me_[NAMELEN]; memcpy(me_, q, strlen(q) + 1); if (q > dir + 1) q--; *q = 0; n[0] = before[0] = first[0] = 0; while (nextname(dir, NULL, n, n) == 1) { if (!picture(n)) continue; if (!first[0]) memcpy(first, n, NAMELEN); if (cur && !back_) { memcpy(before, n, NAMELEN); got = 1; break; } if (!strcmp(n, me_)) { cur = 1; if (back_) { got = before[0]; break; } } else if (back_ || !p->path[0]) { memcpy(before, n, NAMELEN); if (!p->path[0]) { got = 1; break; } } } if (!got) { if (!first[0]) { say("No pictures in this folder (PGM and PPM are understood)."); return; } memcpy(before, first, NAMELEN); } join(p->path, dir, before); } retitle(w, before); iload(w); redraw(w); }
static void idraw(struct win *w, int x, int y, int cw, int ch)
{
	struct pic *p = I(w); int i, j; char b[60]; back(x, y, cw, ch); fill(x, y, cw, ch - 1, INK);
	if (p->d) { int X = x + (cw - p->tw) / 2, Y = 2 * y + (2 * (ch - 1) - p->th) / 2; for (j = 0; j < p->th; j++) { if ((Y + j) >> 1 < clip.y || (Y + j) >> 1 >= clip.y + clip.h) continue; for (i = 0; i < p->tw; i++) if (X + i < x + cw) dot(X + i, Y + j, p->d[j * p->tw + i]); } fmt(b, "%d x %d", p->w, p->h); }
	else if (p->failed) { text(x + 3, y + 2, "This picture cannot be read.", WHITE, -1, cw - 4); text(x + 3, y + 3, "PGM and PPM with 8 bits are understood.", BLUSH, -1, cw - 4); b[0] = 0; }
	else { for (j = clip.y * 2; j < (clip.y + clip.h) * 2; j++) for (i = clip.x; i < clip.x + clip.w; i++) { int c = raspberry(i - x - cw / 2, j - 2 * y - (ch - 1), cw, 2 * (ch - 1)); if (c) dot(i, j, c); } fmt(b, "No picture yet: the arrows look for one"); }
	i = x + 1; i += btn(1, i, y + ch - 1, "\xe2\x86\x90", 0); i += btn(2, i, y + ch - 1, "\xe2\x86\x92", 0); text(i + 1, y + ch - 1, b, DIM, -1, cw - 14);
}
static void ikey(struct win *w, int k) { if (k == K_LEFT || k == K_UP) istep(w, 1); else if (k == K_RIGHT || k == ' ' || k == K_DOWN) istep(w, 0); else if (k == 'r') iload(w), redraw(w); else nokey(w, k); }
static void imouse(struct win *w, int what, int x, int y) { int h; if (what == DOWN && (h = probe(w, x, y))) istep(w, h == 1); }
static void iclose(struct win *w) { giveback(I(w)->d, I(w)->room); one_page(w); }
const struct app app_pics = { "Pictures", 56, 23, iopen, idraw, ikey, imouse, NULL, iclose };
/* ---- Programming: files at the left, an editor with tabs, the output below ---- */
#define NTAB 4
#define LISTW(w) ((w)->w > 60 ? 20 : 0)
struct code { struct edit e; struct edit tab[NTAB]; int cur, ntab, n, sel, top, list, panel, line; struct win *host; struct win out; struct { u8 home; char name[31]; } p[60]; struct more more; };
_Static_assert(sizeof(struct code) <= 8192 - 2500, "two pages"); _Static_assert(__builtin_offsetof(struct code, e) == 0, "the editor finds its text at the beginning");
#define C(w) ((struct code *)(w)->data)
static const char *const ldir[] = { "/usr/share/examples", "/root" };
static int program(const char *n) { return ends(n, ".lyne") || ends(n, ".c") || ends(n, ".h") || ends(n, ".sh") || ends(n, ".py"); }
static void cscan(struct code *t) { int d; char n[NAMELEN]; t->n = 0; for (d = 1; d >= 0; d--) { n[0] = 0; while (nextname(ldir[d], NULL, n, n) == 1) if (program(n) && t->n < 60 && strlen(n) < 31) { t->p[t->n].home = d; memcpy(t->p[t->n++].name, n, strlen(n) + 1); } } if (t->sel >= t->n) t->sel = 0; }
struct win *code_out(struct win *w) { return C(w)->panel ? &C(w)->out : NULL; }
struct win *code_focus(struct win *w) { struct code *t = C(w); return t->list ? NULL : t->panel == 2 ? &t->out : w; }
int unsaved(struct win *w) { int i; if (w->app == APP_NOTES) return 0; if (w->busy) return 1; if (w->app == APP_CODE) for (i = 0; i < C(w)->ntab; i++) if (i != C(w)->cur && C(w)->tab[i].mod) return 1; return 0; }
static void ctitle(struct win *w) { struct code *t = C(w); int i; char b[60], n[36]; for (i = 0; i < t->n; i++) if (!strcmp(last_(t->e.path), t->p[i].name) && t->p[i].home == !strncmp(t->e.path, "/root", 5)) { t->sel = i; break; } { const char *q = C(w)->e.path[0] ? last_(C(w)->e.path) : "new"; u32 l = strlen(q); if (l > 22) l = 22; memcpy(n, q, l); n[l] = 0; retitle(w, fmt(b, "%s - " CODE_NAME, n)); } }
static void cgo(struct win *w, int i) { struct code *t = C(w); t->e.mod = w->busy; t->tab[t->cur] = t->e; t->e = t->tab[t->cur = i]; fresh(&t->e); w->busy = t->e.mod; ctitle(w); redraw(w); }
static void cload(struct win *w, const char *path)
{
	struct code *t = C(w); int i; t->list = 0; if (t->panel == 2) t->panel = 1; if (path) for (i = 0; i < t->ntab; i++) if (!strcmp(i == t->cur ? t->e.path : t->tab[i].path, path)) { cgo(w, i); return; }
	if (t->ntab && !t->e.path[0] && !w->busy && !t->e.n) giveback(t->e.b, t->e.room); else { if (t->ntab == NTAB) { say("Four files are open: close one first (Ctrl-W)."); return; } if (t->ntab) t->e.mod = w->busy, t->tab[t->cur] = t->e; t->cur = t->ntab++; }
	if (eload(w, path) < 0) { t->ntab--; if (t->ntab) t->e = t->tab[t->cur = t->ntab - 1], w->busy = t->e.mod; } ctitle(w); redraw(w);
}
void code_open(struct win *w, const char *path) { cload(w, path); }
static void cshut(struct win *w, int i) { struct code *t = C(w); static u32 at; if (i != t->cur) cgo(w, i); if (w->busy && (!at || now - at > 5000)) { at = now; say("Not saved. Ctrl-S saves; close it again now to lose the changes."); return; } at = 0; giveback(t->e.b, t->e.room); w->busy = 0; for (t->ntab--; i < t->ntab; i++) t->tab[i] = t->tab[i + 1]; if (!t->ntab) { cload(w, NULL); return; } t->cur = t->cur < t->ntab ? t->cur : t->ntab - 1; t->e = t->tab[t->cur]; fresh(&t->e); w->busy = t->e.mod; ctitle(w); redraw(w); }
static int copen(struct win *w, const char *a) { struct code *t = get(8192); if (!t) return -1; w->data = t; t->host = w; t->line = -1; room_(&t->e, &t->more, (char *)t + 8192); cscan(t); if (!a && t->n) { char p[80]; join(p, ldir[t->p[0].home], t->p[0].name); cload(w, p); } else cload(w, a); if (!t->ntab) { giveback(t, 8192); return -1; } return 0; }
static void cstop(struct win *w) { struct code *t = C(w); if (t->panel) app_term.close(&t->out), t->panel = 0; redraw(w); }
static void crun(struct win *w)	/* saves, compiles and runs; what it says is below, and there it can be answered */
{
	struct code *t = C(w); char c[90]; if (w->busy) { save(w); redraw(w); if (w->busy) return; } if (!t->e.path[0]) { save(w); redraw(w); return; } if (!program(t->e.path) || ends(t->e.path, ".h")) { say("PicoLyne, C and shell programs run here."); return; } if (!how(c, t->e.path)) return;
	cstop(w); t->e.err = 0; memset(&t->out, 0, sizeof t->out); t->out.used = t->out.max = 1; t->out.app = APP_CODE; t->out.w = w->w - LISTW(w); t->out.h = w->h / 3 + 1; if (app_term.open(&t->out, c) < 0) { say("Not enough memory."); return; } t->panel = 2; t->list = 0; redraw(w);
}
void code_done(struct win *out)	/* the program has ended: was there a complaint about a line? */
{
	struct code *t = (void *)((char *)out - __builtin_offsetof(struct code, out)); struct edit *e = &t->e; int l; if ((l = term_find(out, last_(e->path), e->why, sizeof e->why))) { e->err = l; goline(e, l); t->panel = 1; } redraw(t->host);
}
static void cdraw(struct win *w, int x, int y, int cw, int ch)
{
	struct code *t = C(w); int side = LISTW(w), ph = t->panel ? w->h / 3 + 1 : 0, i, X = x + side, k, last = -1; back(x, y, cw, ch); nested = 1;
	if (side) { fill(x, y, side, ch, SIDE); k = y; for (i = t->top; i < t->n && k < y + ch; i++) { int on = i == t->sel; if (t->p[i].home != last) { last = t->p[i].home; text(x + 1, k++, last ? "YOURS" : "EXAMPLES", DIM | B, SIDE, side - 2); if (k >= y + ch) break; } if (on) fill(x, k, side, 1, t->list ? ACCENT : SELECT); { const char *n = t->p[i].name; int c = ends(n, ".lyne") ? ACCENT : ends(n, ".c") || ends(n, ".h") ? SKY : LEAF; put(x + 1, k, 0x25aa, on ? SELTEXT : c, -1); text(x + 3, k, n, on ? SELTEXT | B : TEXT, -1, side - 4); } zone_(100 + i, x, k++, side, 1); } }
	fill(X, y, cw - side, 1, IDLE); for (i = 0, k = X; i < t->ntab && k < x + cw - 19; i++) { const struct edit *e = i == t->cur ? &t->e : t->tab + i; int on = i == t->cur, m = i == t->cur ? w->busy : e->mod, n; const char *s = e->path[0] ? last_(e->path) : "new"; n = strlen(s); if (n > 14) n = 14; fill(k, y, n + 5, 1, on ? PAGE : IDLE); text(k + 1, y, s, on ? TEXT | B : IDLETEXT, -1, n); put(k + n + 2, y, m ? 0x2022 : 0xd7, on ? ACCENT : IDLETEXT, -1); zone_(20 + i, k, y, n + 1, 1); zone_(30 + i, k + n + 1, y, 3, 1); k += n + 5; }
	put(k + 1, y, '+', DIM, -1); zone_(5, k, y, 3, 1); btn(40, x + cw - 14, y, "Plot", 0); btn(6, x + cw - 7, y, t->panel && !term_dead(&t->out) ? "Stop" : "Run ", 1);
	edraw(w, X, y + 1, cw - side, ch - 1 - ph); if (!t->e.n && cw - side > 60) { static const char *const h[] = { "F5 or Ctrl-R    runs it, Ctrl-P draws the numbers it prints", "Tab             completes a name: try  an  and Tab", "Ctrl-F Ctrl-Z   find and replace, undo", "Ctrl-D          goes to where a name is defined", "Ctrl-O          files and examples, some for sensors" }; for (k = 0; k < 5; k++) text(X + 8, y + 5 + k, h[k], DIM, -1, cw - side - 9); } if (t->e.err && !t->e.asking) { fill(X, y + 1, cw - side, 1, DEEP); text(X + 1, y + 1, t->e.why, WHITE | B, -1, cw - side - 2); }
	if (ph) { struct win *o = &t->out; o->x = X; o->y = y + ch - ph; o->w = cw - side; o->h = ph; fill(X, o->y, o->w, 1, t->panel == 2 ? FRAME : IDLE); text(X + 1, o->y, "Output", (t->panel == 2 ? FRAMETEXT : IDLETEXT) | B, -1, 10); text(X + 9, o->y, term_dead(o) ? "ended" : "running", term_dead(o) ? DIM : LEAF, -1, 10); put(X + o->w - 3, o->y, 0xd7, ACCENT, -1); app_term.draw(o, X, o->y + 1, o->w, ph - 1); zone_(8, X, o->y, o->w, ph); zone_(7, X + o->w - 5, o->y, 5, 1); }
	nested = 0;
}
static void copen_sel(struct win *w) { struct code *t = C(w); char p[80]; if (t->sel < t->n) cload(w, join(p, ldir[t->p[t->sel].home], t->p[t->sel].name)); }
static void cplot(struct win *w)	/* the same, with its numbers in the Plot window */
{ struct code *t = C(w); char c[90]; if (w->busy || !t->e.path[0]) { save(w); redraw(w); if (w->busy || !t->e.path[0]) return; } if (program(t->e.path) && !ends(t->e.path, ".h") && how(c, t->e.path)) launch(APP_PLOT, c); }
static void ckey(struct win *w, int k)
{
	struct code *t = C(w); int asked = t->e.asking; if (k == K_F1 + 4) { crun(w); return; } if (k == ((K_F1 + 4) | K_SHIFT)) { cstop(w); return; } if (k == K_F1 + 7) { if (t->panel) t->list = 0, t->panel = 3 - t->panel, redraw(w); return; }
	if (t->list) { int rows = w->h - 4; if (k == 27 || k == 9) t->list = 0; else if (k == '\r') { copen_sel(w); return; } t->sel += k == K_DOWN ? 1 : k == K_UP ? -1 : k == K_PGDN ? 8 : k == K_PGUP ? -8 : 0; if (t->sel >= t->n) t->sel = t->n - 1; if (t->sel < 0) t->sel = 0; if (t->sel < t->top) t->top = t->sel; if (t->sel >= t->top + rows) t->top = t->sel - rows + 1; redraw(w); return; }
	if (t->panel == 2) { if (term_dead(&t->out)) { if (k == '\r' || k == 27 || k == 'q') t->panel = 1, redraw(w); else if (k == K_PGUP || k == K_PGDN || k & K_SHIFT) app_term.key(&t->out, k | K_SHIFT); } else app_term.key(&t->out, k == 22 ? K_INS | K_SHIFT : k); return; }
	if (k == 15) { t->list = 1; redraw(w); return; } if (k == 14) { cload(w, NULL); return; } if (k == 23) { cshut(w, t->cur); return; } if (k == (9 | K_ALT) || k == (K_RIGHT | K_ALT)) { if (t->ntab > 1) cgo(w, (t->cur + 1) % t->ntab); return; } if (k == 18) { crun(w); return; } if (k == 16) { cplot(w); return; }
	if (k == 27 && !asked && !t->e.m->p.n) { if (t->e.err) t->e.err = 0; else if (t->panel == 1 && term_dead(&t->out)) { cstop(w); return; } } ekey(w, k); if (t->e.err && w->busy) t->e.err = 0; if (asked && !t->e.asking) cscan(t); if (asked) ctitle(w);
}
static void cmouse(struct win *w, int what, int x, int y)
{
	struct code *t = C(w); int h, side = LISTW(w); if (what == MOVE || what == UP) { if (t->panel == 2) { app_term.mouse(&t->out, what, x - side, y - (t->out.y - w->y - 1) - 1); redraw(w); } if (t->panel != 2 && !t->list && x >= side) emouse(w, what, x - side, y - 1); return; } h = probe(w, x, y);
	if (what == WHEELUP || what == WHEELDOWN) { if (x < side) { t->top += what == WHEELUP ? -3 : 3; if (t->top > t->n - 4) t->top = t->n - 4; if (t->top < 0) t->top = 0; redraw(w); } else if (h == 8) app_term.mouse(&t->out, what, x - side, 0); else emouse(w, what, 0, 0); return; }
	if (h >= 100) { t->sel = h - 100; copen_sel(w); return; } if (h >= 30 && h < 40) { cshut(w, h - 30); return; } if (h >= 20 && h < 30) { t->list = 0; cgo(w, h - 20); return; } if (h == 5) { cload(w, NULL); return; } if (h == 40) { cplot(w); return; } if (h == 6) { if (t->panel && !term_dead(&t->out)) cstop(w); else crun(w); return; } if (h == 7) { cstop(w); return; } if (h == 8) { t->panel = 2; t->list = 0; app_term.mouse(&t->out, what, x - side, y - (t->out.y - w->y - 1) - 1); redraw(w); return; }
	t->list = 0; if (t->panel == 2) t->panel = 1; if (h == 1) ekey(w, 19); else if (h == 3) copy_(w, 0); else if (h == 4) ekey(w, 22); else if (h == 9) ask_find(w); else if (y > 1 && x >= side) emouse(w, what, x - side, y - 1); redraw(w);
}
static void cclose(struct win *w) { struct code *t = C(w); int i; if (t->panel) app_term.close(&t->out); t->tab[t->cur] = t->e; for (i = 0; i < t->ntab; i++) giveback(t->tab[i].b, t->tab[i].room); giveback(t, 8192); }
const struct app app_code = { CODE_NAME, 92, 28, copen, cdraw, ckey, cmouse, NULL, cclose };
/* ---- Settings ---- */
/* its second page: what ties the board to other computers. Each line says how it stands and opens the command that changes it in a terminal window */
static u8 links; static const char *home_(void) { const char *h = env("HOME"); return h && strlen(h) < 80 ? h : "/root"; }
static int first_line(const char *path, char *b, int n) { int d = sys(NR_open, path, 0, 0), r, i; if (d < 0) return 0; r = sys(NR_read, d, b, n - 1); sys(NR_close, d); if (r < 0) r = 0; for (i = 0; i < r && b[i] != '\n'; i++) if ((u8)b[i] < 32) b[i] = ' '; b[i] = 0; return 1; }
static int there(const char *path) { int d = sys(NR_open, path, 0, 0); if (d >= 0) sys(NR_close, d); return d >= 0; }
static int mounted(char *b, int n)	/* the first folder of another computer; how many there are */
{ char t[700]; int d = sys(NR_open, "/proc/mounts", 0, 0), r, k = 0; char *p, *e; *b = 0; if (d < 0) return 0; r = sys(NR_read, d, t, sizeof t - 1); sys(NR_close, d); t[r > 0 ? r : 0] = 0; for (p = t; *p; p = e) { char *q; for (e = p; *e && *e != '\n'; e++) ; if (*e) *e++ = 0; for (q = p; *q && strncmp(q, " folder ", 8); q++) ; if (!*q) continue; *q = 0; if (!k++) { for (r = 0; p[r] && p[r] != ' ' && r < n - 1; r++) b[r] = p[r]; b[r] = 0; } } return k; }
static const char *const pkg_[] = { "notify", "tailscale", "wireguard", "bluetooth" }; static char shared[60];
static int installed(int i) { char h[200]; return there(join(h, "/usr/local/bin", pkg_[i - 3])); }
static void ldraw(int x, int y, int cw, int ch)
{
	static const char *const what[] = { "Wi-Fi", "Folder", "E-mail", "Messages", "Tailscale", "WireGuard", "Bluetooth" }; char b[90], h[200]; int i, X = x + 13;
	for (i = 0; i < 7; i++) {
		int Y = y + 2 + 2 * i, r = x + cw - 2, off = 0; const char *go = "Set up", *go2 = NULL; *b = 0;	/* go2: a second button */
		if (i > 2 && !installed(i)) fmt(b, "not installed"), off = 1, go = "Install";
		else if (i == 0) fmt(b, "%s", f.net[0] ? f.net : "not connected"), go = "Networks";
		else if (i == 1) { int n = mounted(shared, sizeof shared); fmt(b, n > 1 ? "%s, %d more" : "%s", n ? shared : "not connected", n - 1); off = !n; go = n ? "Open" : "Connect"; if (n) go2 = "End"; }
		else if (i == 2 || i == 3) { off = !there(join(h, home_(), i == 2 ? ".mail" : ".notify/first")); fmt(b, off ? "not set up" : "ready"); if (!off) go = "Try it", go2 = "Set up"; }
		else if (i == 6) go = "Who is near";
		else if (!first_line(i == 4 ? "/tmp/.tailscale" : "/tmp/.wireguard", b, 40)) fmt(b, "off"), off = 1, go = i == 4 ? "Turn on" : "How"; else go = "State", go2 = "Turn off";
		text(x + 2, Y, what[i], TEXT | B, -1, 11); if (go2) r -= strlen(go2) + 2, btn(40 + i, r, Y, go2, 0), r--; r -= strlen(go) + 2; btn(20 + i, r, Y, go, 0); text(X, Y, b, off ? DIM : TEXT, -1, r - X - 1);
	}
	text(x + 2, y + ch - 1, "What is missing comes from the Store", DIM, -1, cw - 4);
}
static void ldo(int i, int second)
{
	static const char *const title[] = { "Wi-Fi", "Folder", "E-mail", "Messages", "Tailscale", "WireGuard", "Bluetooth" }; char c[300], h[200]; *c = 0;
	if (i > 2 && !installed(i)) fmt(c, "pkg install %s", pkg_[i - 3]);
	else if (i == 0) fmt(c, "wifi scan; echo; echo 'wifi join NAME connects'");
	else if (i == 1) { if (!mounted(shared, sizeof shared)) fmt(c, "folder-setup"); else if (!second) { launch(APP_FILES, shared); return; } else fmt(c, "folder off '%s' && echo 'It is a directory of the board again.'", shared); }
	else if (i == 2) fmt(c, second || !there(join(h, home_(), ".mail")) ? "mail setup" : "printf 'To which address: '; read a && echo 'Hello from the board' | mail -s 'Hello' \"$a\" && echo Sent.");
	else if (i == 3) fmt(c, second || !there(join(h, home_(), ".notify/first")) ? "notify setup" : "notify 'Hello from the board' && echo 'Sent: look at your telephone.'");
	else if (i == 4) fmt(c, second ? "tailscale down && echo 'Tailscale is off. Its memory is free again.'" : "if [ -e /tmp/.tailscale ]; then tailscale; else tailscale up; fi");
	else if (i == 5) fmt(c, second ? "wireguard down && echo 'WireGuard is off.'" : "wireguard; echo; echo 'wireguard up FILE.conf starts one'");
	else fmt(c, "bluetooth scan");
	term_run(c, title[i]);
}
static void sdraw(struct win *w, int x, int y, int cw, int ch)
{
	static const char *const wn[] = { "Raspberry", "Hills", "Plain" }; char b[80]; int i, X = x + 16, Y = y + 2; (void)w; back(x, y, cw, ch); btn(11, x + 2 + btn(12, x + 2, y, "General", !links), y, "Connections", links); if (links) { ldraw(x, y, cw, ch); return; }
	text(x + 2, Y, "Appearance", TEXT | B, -1, 13); i = X; i += btn(1, i, Y, "Dark", !theme); btn(2, i, Y, "Light", theme); Y += 2; text(x + 2, Y, "Wallpaper", TEXT | B, -1, 13); { int k; for (i = X, k = 0; k < 3; k++) i += btn(3 + k, i, Y, wn[k], wallpaper == k); } Y += 2;
	text(x + 2, Y, "Pictures", TEXT | B, -1, 13); i = X; i += btn(8, i, Y, blocks ? "Find out" : mac ? "Found: macOS" : "Found: exact", !blocks); i += btn(9, i, Y, "macOS", blocks == 1); btn(10, i, Y, "Exact", blocks == 2); Y += 2;
	text(x + 2, Y, "Wi-Fi", TEXT | B, -1, 13); text(X, Y, f.net[0] ? f.net : "not connected", TEXT, -1, cw - 18); Y++; text(X, Y, f.ip[0] ? f.ip : "no address", DIM, -1, cw - 18); Y++; btn(7, X, Y, "Look for networks", 0); Y += 2;
	text(x + 2, Y, "Board", TEXT | B, -1, 13); fmt(b, "%d KB of %d KB in use", f.mem, f.total); text(X, Y, b, TEXT, -1, cw - 18); Y++; fmt(b, "%d \xc2\xb0""C, running for %d h %02d min", f.temp, f.up / 3600, f.up / 60 % 60); text(X, Y, b, DIM, -1, cw - 18); Y += 2;
	text(x + 2, Y, "Desktop", TEXT | B, -1, 13); fmt(b, "%d x %d, %d KB sent", W, H, sent >> 10); text(X, Y, b, TEXT, -1, cw - 18); Y++; text(X, Y, "F1 or Ctrl-] is where the keys begin", DIM, -1, cw - 18);
}
void relay(void);
static void sdo(int h) { if (h == 11 || h == 12) { links = h == 11; redraw(focused()); return; } if (h >= 20) { ldo(h % 20, h >= 40); return; } if (h >= 8 && h <= 10) { static int found = -1; if (!blocks) found = mac; blocks = h - 8; mac = blocks ? blocks == 1 : found > 0; relay(); } if (h == 1 || h == 2) set_theme(h - 1); else if (h >= 3 && h < 6) wallpaper = h - 3, all(); else if (h == 7) { term_run("wifi scan; echo; echo 'wifi join NAME connects'", "Wi-Fi"); return; } if (h) keep_settings(); }
static void skey(struct win *w, int k) { if (k == 'd') sdo(1); else if (k == 'l') sdo(2); else if (k == 'w') sdo(3 + (wallpaper + 1) % 3); else if (k == 's') sdo(7); else if (k == '\t' || k == 'n' || (k == 27 && links)) sdo(links ? 12 : 11); else if (links && k > '0' && k < '8') ldo(k - '1', 0); else nokey(w, k); }
static void smouse(struct win *w, int what, int x, int y) { if (what == DOWN) sdo(probe(w, x, y)); }
const struct app app_set = { "Settings", 58, 19, NULL, sdraw, skey, smouse, redraw, NULL };
#include "small.h"
