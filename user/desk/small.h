/* Calendar, Calculator and Notes: three small windows that are in the menu. Part of apps.c. */
static const char *mine_(char *p, const char *name) { const char *h = env("HOME"); return fmt(p, "%s/%s", h && strlen(h) < 60 ? h : "/root", name); }
/* ---- Calendar: what there is on a day stands in $HOME/.calendar, a line for each: 2027-01-15 dentist ---- */
#define CALB (8192 - 120)
struct cal { int y, m, d, n, sel, asking; char ask[61]; char b[CALB]; };
#define K(w) ((struct cal *)(w)->data)
static void today(int *y, int *m, int *d) { char r[80]; struct ts t; struct when n; sys(NR_clock_gettime, 0, &t); when((u32)t.s, tzrule(r), &n); *y = n.y; *m = n.mo; *d = n.d; }
static int mdays(int y, int m) { return m == 2 ? 28 + (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) : 30 + ((m + (m > 7)) & 1); }
static void cput(struct cal *t) { char p[96]; if (put_file(mine_(p, ".calendar"), t->b, t->n)) say("The calendar cannot be written: is there room?"); }
static char *cday(struct cal *t, int y, int m, int d, int k)	/* the kth line of a day, or NULL */
{ char s[16], *p = t->b, *e; fmt(s, "%04d-%02d-%02d", y, m, d); for (; *p; p = *e ? e + 1 : e) { for (e = p; *e && *e != '\n'; e++) ; if (!strncmp(p, s, 10) && p[10] == ' ' && !k--) return p; } return NULL; }
static int calopen(struct win *w, const char *arg) { struct cal *t = get(8192); char p[96]; long n; (void)arg; if (!t) return -1; w->data = t; today(&t->y, &t->m, &t->d); n = load(mine_(p, ".calendar"), t->b, CALB); if (n >= CALB - 1) { giveback(t, 8192); say("The calendar is too long for this window."); return -1; } t->n = n > 0 ? n : 0; t->b[t->n] = 0; return 0; }
static void caldraw(struct win *w, int x, int y, int cw, int ch)
{
	static const char *const month[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" }; struct cal *t = K(w); char b[40], *p; int i, k, ty, tm, td, first = (days(t->y, t->m, 1) + 3) % 7, last = mdays(t->y, t->m), X = x + 2, Y = y + 3, L = cw > 52 ? x + 31 : x + 2, T = cw > 52 ? y + 1 : y + 10; back(x, y, cw, ch); today(&ty, &tm, &td);
	btn(1, X, y + 1, "<", 0); btn(2, X + 24, y + 1, ">", 0); fmt(b, "%s %d", month[t->m - 1], t->y); text(X + 14 - strlen(b) / 2, y + 1, b, TEXT | B, -1, 20); zone_(3, X + 6, y + 1, 16, 1);
	for (i = 0; i < 7; i++) text(X + 1 + i * 4, Y, "Mo\0Tu\0We\0Th\0Fr\0Sa\0Su" + i * 3, i > 4 ? ACCENT : DIM, -1, 2);
	for (i = 1; i <= last; i++) { int c = (first + i - 1) % 7, r = (first + i - 1) / 7, on = i == t->d, now_ = i == td && t->m == tm && t->y == ty; if (on) fill(X + c * 4, Y + 1 + r, 4, 1, SELECT); fmt(b, "%2d", i); text(X + 1 + c * 4, Y + 1 + r, b, now_ ? ACCENT | B : on ? SELTEXT : c > 4 ? DIM : TEXT, -1, 2); if (cday(t, t->y, t->m, i, 0)) put(X + 3 + c * 4, Y + 1 + r, 0x2022, LEAF, -1); zone_(100 + i, X + c * 4, Y + 1 + r, 4, 1); }
	fmt(b, "%d %s", t->d, month[t->m - 1]); text(L, T, b, TEXT | B, -1, 20); for (k = 0; (p = cday(t, t->y, t->m, t->d, k)) && T + 2 + k < y + ch - 1; k++) { int l = 0, room = x + cw - L - 3; char s[64]; while (p[11 + l] && p[11 + l] != '\n' && l < 62) s[l] = p[11 + l], l++; while (l && (p[11 + l] & 0xc0) == 0x80) l--; s[l] = 0; if (k == t->sel) fill(L - 1, T + 2 + k, room + 2, 1, SELECT); put(L, T + 2 + k, 0x25aa, LEAF, -1); text(L + 2, T + 2 + k, s, k == t->sel ? SELTEXT : TEXT, -1, room - 2); zone_(200 + k, L - 1, T + 2 + k, room + 2, 1); }
	if (!k && !t->asking) text(L, T + 2, "Nothing on this day", DIM, -1, x + cw - L - 2); if (t->asking) { const char *q = t->ask; int room = cw - 7; i = 0; { const char *z; for (z = q; *z; z++) i += (*z & 0xc0) != 0x80; } while (i > room) { q++; while ((*q & 0xc0) == 0x80) q++; i--; } fill(x + 2, y + ch - 1, cw - 4, 1, FIELD); i = text(x + 3, y + ch - 1, q, TEXT, FIELD, room); if (focused() == w) curx = x + 3 + i, cury = y + ch - 1; }
	else { fill(x, y + ch - 1, cw, 1, PAGE); i = x + 2; i += btn(4, i, y + ch - 1, "Add", 0); i += btn(5, i, y + ch - 1, "Delete", 0); btn(6, i, y + ch - 1, "Today", t->y == ty && t->m == tm && t->d == td); }
}
static void cmove(struct cal *t, int by) { int i; for (i = by < 0 ? -by : by; i; i--) if (by < 0) { if (--t->d < 1) { if (--t->m < 1) t->m = 12, t->y--; if (t->y < 1970) { t->y = 1970; t->m = t->d = 1; return; } t->d = mdays(t->y, t->m); } } else if (++t->d > mdays(t->y, t->m)) { t->d = 1; if (++t->m > 12) t->m = 1, t->y++; if (t->y > 2099) { t->y = 2099; t->m = 12; t->d = 31; return; } } t->sel = 0; }
static void cmonth(struct cal *t, int by) { int d = t->d; t->d = 1; if (by > 0) cmove(t, mdays(t->y, t->m)); else { cmove(t, -1); t->d = 1; } t->d = d > mdays(t->y, t->m) ? mdays(t->y, t->m) : d; }
static int utf_(char *s, int k) { int n = 0; if (k < 128) s[n++] = k; else if (k < 2048) s[n++] = 192 | k >> 6, s[n++] = 128 | (k & 63); else s[n++] = 224 | k >> 12, s[n++] = 128 | (k >> 6 & 63), s[n++] = 128 | (k & 63); return n; }
static int typed(char *s, int max, int k)	/* a line that is being typed */
{ int n = strlen(s), base = k & 0x1ffff; if (k == 127 || k == 8) { while (n && (s[n - 1] & 0xc0) == 0x80) n--; if (n) n--; s[n] = 0; return 1; } if (k == 21) { s[0] = 0; return 1; } if (k & (K_ALT | K_CTRL) || base >= 0x10000 || base < 32 || n + 3 > max) return 0; n += utf_(s + n, base); s[n] = 0; return 1; }
static void cadd(struct cal *t) { int l = strlen(t->ask); if (!l) return; if (t->n + l + 13 > CALB - 1) { say("The calendar is full."); return; } if (t->n && t->b[t->n - 1] != '\n') t->b[t->n++] = '\n'; fmt(t->b + t->n, "%04d-%02d-%02d ", t->y, t->m, t->d); t->n += 11; memcpy(t->b + t->n, t->ask, l); t->n += l; t->b[t->n++] = '\n'; t->b[t->n] = 0; cput(t); }
static void cdel(struct cal *t) { char *p = cday(t, t->y, t->m, t->d, t->sel), *e; if (!p) { say("Nothing to delete on this day."); return; } for (e = p; *e && *e != '\n'; e++) ; if (*e) e++; memmove(p, e, t->b + t->n + 1 - e); t->n -= e - p; if (t->sel) t->sel--; cput(t); }
static void caldo(struct win *w, int h) { struct cal *t = K(w); if (h == 1) cmonth(t, -1); else if (h == 2) cmonth(t, 1); else if (h == 3 || h == 6) today(&t->y, &t->m, &t->d), t->sel = 0; else if (h == 4) t->asking = 1, t->ask[0] = 0; else if (h == 5) cdel(t); else if (h >= 200) t->sel = h - 200; else if (h > 100) t->d = h - 100, t->sel = 0; redraw(w); }
static void calkey(struct win *w, int k)
{
	struct cal *t = K(w); if (t->asking) { if (k == 27) t->asking = 0; else if (k == '\r') t->asking = 0, cadd(t); else typed(t->ask, 60, k); redraw(w); return; }
	switch (k) { case K_LEFT: cmove(t, -1); break; case K_RIGHT: cmove(t, 1); break; case K_UP: cmove(t, -7); break; case K_DOWN: cmove(t, 7); break; case K_PGUP: case '<': cmonth(t, -1); break; case K_PGDN: case '>': cmonth(t, 1); break; case K_HOME: case 't': caldo(w, 6); return; case '\r': case 'a': case 'n': caldo(w, 4); return; case K_DEL: case 'd': caldo(w, 5); return; case 9: t->sel = cday(t, t->y, t->m, t->d, t->sel + 1) ? t->sel + 1 : 0; break; default: nokey(w, k); return; } redraw(w);
}
static void calmouse(struct win *w, int what, int x, int y) { int h; if (what == WHEELUP || what == WHEELDOWN) { caldo(w, what == WHEELUP ? 1 : 2); return; } if (what != DOWN && what != TWICE) return; K(w)->asking = 0; h = probe(w, x, y); caldo(w, h); if (what == TWICE && h > 100 && h < 200) caldo(w, 4); }
static void calclose(struct win *w) { giveback(w->data, 8192); }
const struct app app_cal = { "Calendar", 64, 16, calopen, caldraw, calkey, calmouse, redraw, calclose };
/* ---- Calculator ---- */
struct calc { char in[61], tape[6][2][34], op[64]; int done, nv, nop; double last, v[64]; };	/* no more than 60 characters are typed, so neither pile can overflow */
#define Q(w) ((struct calc *)(w)->data)
static int cerr_;	/* 1: not understood, 2: division by zero, 3: no such number */
static double root(double v) { double x = v > 1 ? v : 1; int i; if (v < 0) { cerr_ = 3; return 0; } if (v == 0) return 0; for (i = 0; i < 1100; i++) { double n = (x + v / x) / 2; if (n >= x && i) break; x = n; } return x; }
static double raised(double a, double n) { double r = 1; int k, neg = n < 0; if (neg) n = -n; if (n == 0.5) r = root(a); else { if (n > 1100 || n != (int)n) { cerr_ = 3; return 0; } for (k = (int)n; k; k >>= 1, a *= a) if (k & 1) r *= a; } if (neg) { if (r == 0) { cerr_ = 2; return 0; } return 1 / r; } return r; }
static const char *digits_(const char *s, double *o)
{
	double v = 0, f = 1; int any = 0; for (; (*s >= '0' && *s <= '9') || *s == ','; s++) if (*s != ',') v = v * 10 + (*s - '0'), any = 1; if (*s == '.') for (s++; *s >= '0' && *s <= '9'; s++) v = v * 10 + (*s - '0'), f *= 10, any = 1; *o = v / f; if (!any) cerr_ = 1;
	if ((*s | 32) == 'e') { int neg = s[1] == '-', e = 0, k = 1 + (neg || s[1] == '+'); if (s[k] >= '0' && s[k] <= '9') { for (s += k; *s >= '0' && *s <= '9'; s++) if ((e = e * 10 + *s - '0') > 400) e = 400; f = raised(10, e); *o = neg ? *o / f : *o * f; } } return s;
}
/* Two piles, for numbers and for what waits for them; they are in the page of the window, so brackets cost no stack.
 * n: the minus of a number, r: a root; both wait for one number, and bind more than * but the minus less than ^ */
static int binds(int c) { return c == '+' || c == '-' ? 1 : c == '*' || c == '/' ? 2 : c == 'n' ? 3 : c == '^' ? 4 : c == 'r' ? 5 : 0; }
static void does(struct calc *t) { int c = t->op[--t->nop]; double *v = t->v + t->nv - 1; if (c == '(') return; if (c == 'n' || c == 'r') { if (t->nv < 1) { cerr_ = 1; return; } *v = c == 'n' ? -*v : root(*v); return; } if (t->nv < 2) { cerr_ = 1; return; } t->nv--; if (c == '+') v[-1] += *v; else if (c == '-') v[-1] -= *v; else if (c == '*') v[-1] *= *v; else if (c == '/') { if (*v == 0) cerr_ = 2; else v[-1] /= *v; } else v[-1] = raised(v[-1], *v); }
static double worth(struct calc *t, const char *s)
{
	int want = 1, c; cerr_ = t->nv = t->nop = 0; for (; !cerr_; ) {
		while (*s == ' ') s++; if (!(c = *s)) break; if (c == 'x') c = '*';
		if (want) { if (c == '+') s++; else if (c == '-') t->op[t->nop++] = 'n', s++; else if (c == '(') t->op[t->nop++] = '(', s++; else if (!strncmp(s, "sqrt", 4)) t->op[t->nop++] = 'r', s += 4; else { double x; if (!strncmp(s, "pi", 2)) x = 3.14159265358979323846, s += 2; else if (!strncmp(s, "ans", 3)) x = t->last, s += 3; else s = digits_(s, &x); t->v[t->nv++] = x; want = 0; } }
		else if (c == '%') t->v[t->nv - 1] /= 100, s++; else if (c == ')') { while (t->nop && t->op[t->nop - 1] != '(' && !cerr_) does(t); if (!t->nop) cerr_ = 1; else t->nop--; s++; }
		else if (binds(c)) { while (t->nop && !cerr_ && binds(t->op[t->nop - 1]) >= binds(c) && !(c == '^' && t->op[t->nop - 1] == '^')) does(t); t->op[t->nop++] = c; want = 1; s++; } else cerr_ = 1;
	}
	if (want && !cerr_) cerr_ = 1; while (t->nop && !cerr_) does(t); if (t->nv != 1 && !cerr_) cerr_ = 1; return cerr_ ? 0 : t->v[0];
}
static char *shown(char *o, double v)	/* twelve digits, as people write them */
{
	char d[16], *p = o; int e = 0, i, n; double m; if (v != v || v > 1e300 || v < -1e300) { memcpy(o, "too large", 10); return o; } if (v < 0) { *p++ = '-'; v = -v; } if (v < 1e-300) { o[0] = '0'; o[1] = 0; return o; }
	for (m = v; m >= 1e22; ) m /= 1e10, e += 10; for (; m >= 1e12; ) m /= 10, e++; while (m < 1e-10) m *= 1e10, e -= 10; while (m < 1e11) m *= 10, e--; { u32 hi, lo; m += 0.5; if (m >= 1e12) m /= 10, e++; hi = (u32)(m / 1e6); lo = (u32)(m - hi * 1e6); for (i = 5; i >= 0; i--) d[i] = '0' + hi % 10, hi /= 10, d[6 + i] = '0' + lo % 10, lo /= 10; } for (n = 12; n > 1 && d[n - 1] == '0'; n--) ; e += 12;	/* 0.d * 10^e */
	if (e > 15 || e < -5) { *p++ = d[0]; if (n > 1) { *p++ = '.'; for (i = 1; i < n; i++) *p++ = d[i]; } fmt(p, "e%d", e - 1); return o; } if (e <= 0) { *p++ = '0'; *p++ = '.'; for (i = e; i; i++) *p++ = '0'; for (i = 0; i < n; i++) *p++ = d[i]; } else { for (i = 0; i < e; i++) *p++ = i < n ? d[i] : '0'; if (n > e) { *p++ = '.'; for (; i < n; i++) *p++ = d[i]; } } *p = 0; return o;
}
static int kopen(struct win *w, const char *arg) { (void)arg; return (w->data = get(4096)) ? 0 : -1; }
static const char keys_[] = "C\0(\0)\0\303\267\0" "7\0" "8\0" "9\0\303\227\0" "4\0" "5\0" "6\0\342\210\222\0" "1\0" "2\0" "3\0+\0" "0\0.\0%\0=\0";
static void kdraw(struct win *w, int x, int y, int cw, int ch)
{
	struct calc *t = Q(w); int i, n, rows = ch >= 15 ? 3 : 1, X = x + (cw - 30) / 2; const char *k = keys_, *q; char b[34]; back(x, y, cw, ch); for (i = 0; i < rows; i++) { int j = rows - 1 - i; if (!t->tape[j][0][0]) continue; n = strlen(t->tape[j][1]); text(x + 2, y + 1 + i, t->tape[j][0], DIM, -1, cw - n - 7); fmt(b, "= %s", t->tape[j][1]); text(x + cw - 4 - n, y + 1 + i, b, DIM, -1, n + 2); }
	fill(x + 1, y + 1 + rows, cw - 2, 1, FIELD); q = t->in; n = strlen(q); if (n > cw - 6) q += n - (cw - 6), n = cw - 6; text(x + cw - 3 - n, y + 1 + rows, q, TEXT | B, FIELD, n); if (!n) text(x + cw - 4, y + 1 + rows, "0", DIM, FIELD, 1); if (focused() == w) curx = x + cw - 3, cury = y + 1 + rows;
	for (i = 0; i < 20; i++, k += strlen(k) + 1) { int c = i % 4, X0 = X + c * 8, Y0 = y + 3 + rows + i / 4 * (ch >= rows + 14 ? 2 : 1); fill(X0, Y0, 6, 1, i == 19 ? ACCENT : c == 3 || i < 3 ? SIDE : FIELD); text(X0 + 2, Y0, k, i == 19 ? WHITE | B : c == 3 || i < 3 ? ACCENT | B : TEXT | B, -1, 2); zone_(1 + i, X0, Y0, 6, 1); }
}
static void kequals(struct win *w)
{
	struct calc *t = Q(w); double v; int i; char r[34]; if (!t->in[0]) return; v = worth(t, t->in); if (cerr_) { say(cerr_ == 2 ? "Division by zero." : cerr_ == 3 ? "There is no such number, or this cannot do it." : "This is not understood: 2+3*4, (1+2)^2, sqrt 2, 20%, ans"); return; } shown(r, v); for (i = 5; i; i--) memcpy(t->tape[i], t->tape[i - 1], sizeof *t->tape);
	{ u32 l = strlen(t->in); if (l > 33) l = 33; memcpy(t->tape[0][0], t->in, l); t->tape[0][0][l] = 0; } memcpy(t->tape[0][1], r, strlen(r) + 1); t->last = v; memcpy(t->in, r, strlen(r) + 1); t->done = 1; clip_put(r, strlen(r));
}
static void kkey(struct win *w, int k)
{
	struct calc *t = Q(w); int n = strlen(t->in); if (k == '\r' || k == '=') kequals(w); else if (k == 127 || k == 8) { if (t->done) t->in[0] = 0; else if (n) t->in[n - 1] = 0; t->done = 0; } else if (k == 'C' || k == 27 || k == K_DEL) { if (!n && k == 27) { shut(w); return; } t->in[0] = 0; t->done = 0; } else if (k == K_UP) { if (t->tape[0][0][0]) memcpy(t->in, t->tape[0][0], 34), t->done = 0; } else if (k == 3) clip_put(t->in, n); else if (k == 22) { const char *s; u32 l = clip_get(&s), i; if (t->done) t->in[0] = 0, t->done = 0; for (i = 0; i < l && i < 60; i++) if (s[i] > ' ') kkey(w, s[i]); } else if (k >= 32 && k < 127 && strchr("0123456789.,+-*/x^()% sqrtpianeE", k)) { if (t->done && strchr("0123456789.(spa", k)) n = 0; t->done = 0; if (n < 60) t->in[n] = k, t->in[n + 1] = 0; } else if (k == 'q') { shut(w); return; } redraw(w);
}
static void kmouse(struct win *w, int what, int x, int y) { static const char c[] = "C()/789*456-123+0.%="; int h; if (what != DOWN && what != TWICE) return; h = probe(w, x, y); if (h) kkey(w, c[h - 1]); }
const struct app app_calc = { "Calculator", 36, 18, kopen, kdraw, kkey, kmouse, NULL, one_page };
/* ---- Notes: the files NAME.txt in /data/notes, where the package notes shows them in the browser, too; for others than root in $HOME/notes ---- */
#define NN 50
struct notes { struct edit e; int n, sel, top, list, asking, sure; u32 at; char dir[72], ask[32]; struct { char name[32]; } p[NN]; struct more more; };
_Static_assert(sizeof(struct notes) <= 8192 - 2500, "two pages"); _Static_assert(__builtin_offsetof(struct notes, e) == 0, "the editor finds its text at the beginning");
#define O(w) ((struct notes *)(w)->data)
static void nkeep(struct win *w) { if (w->busy && O(w)->e.path[0]) { int a = O(w)->e.asking; save(w); O(w)->e.asking = a; } }
static void nscan(struct notes *t) { char f[NAMELEN]; int i, j; t->n = 0; f[0] = 0; while (nextname(t->dir, NULL, f, f) == 1) { u32 l = strlen(f); if (f[0] != '.' && ends(f, ".txt") && l > 4 && l < 36 && t->n < NN) { f[l - 4] = 0; for (i = 0; i < t->n && strcmp(t->p[i].name, f) < 0; i++) ; for (j = t->n++; j > i; j--) t->p[j] = t->p[j - 1]; memcpy(t->p[i].name, f, l - 3); memcpy(f + l - 4, ".txt", 5); } } if (t->sel >= t->n) t->sel = t->n ? t->n - 1 : 0; }
static void nshow(struct win *w)	/* the one that is chosen goes into the editor */
{ struct notes *t = O(w); char p[120], b[48]; nkeep(w); if (t->e.b) giveback(t->e.b, t->e.room); t->e.b = NULL; if (t->n) fmt(p, "%s/%s.txt", t->dir, t->p[t->sel].name); eload(w, t->n ? p : NULL); w->busy = 0; t->sure = 0; if (t->n) retitle(w, fmt(b, "%s", t->p[t->sel].name)); else retitle(w, "Notes"); redraw(w); }
static int noopen(struct win *w, const char *arg)
{ struct notes *t = get(8192); char p[72]; (void)arg; if (!t) return -1; w->data = t; room_(&t->e, &t->more, (char *)t + 8192); if (sys(201)) mine_(p, "notes"); else memcpy(p, "/data/notes", 12); memcpy(t->dir, p, strlen(p) + 1); sys(NR_mkdir, t->dir, 0755); nscan(t); if (!t->n) { char f[120]; static const char hello[] = "What is written here is kept by itself.\n"; put_file(fmt(f, "%s/Welcome.txt", t->dir), hello, sizeof hello - 1); nscan(t); } nshow(w); if (!t->e.b) { giveback(t, 8192); return -1; } return 0; }
static void nodraw(struct win *w, int x, int y, int cw, int ch)
{
	struct notes *t = O(w); int side = cw > 50 ? 18 : 12, i, rows = ch - 3; back(x, y, cw, ch); nested = 1; fill(x, y, side, ch, SIDE); if (t->sel < t->top) t->top = t->sel; if (t->sel >= t->top + rows) t->top = t->sel - rows + 1;
	for (i = 0; i < rows && t->top + i < t->n; i++) { int k = t->top + i, on = k == t->sel; if (on) fill(x, y + 1 + i, side, 1, t->list ? ACCENT : SELECT); text(x + 1, y + 1 + i, t->p[k].name, on ? SELTEXT | B : TEXT, -1, side - 2); zone_(100 + k, x, y + 1 + i, side, 1); } btn(20, x + 1, y + ch - 1, "New", 0); if (side > 14) btn(21, x + 7, y + ch - 1, "Delete", t->sure);
	if (t->n) edraw(w, x + side, y, cw - side, ch); else text(x + side + 2, y + 2, "No note yet: New, or Ctrl-N", DIM, -1, cw - side - 3);
	if (t->asking) { fill(x + side, y, cw - side, 1, FIELD); i = text(x + side + 1, y, "Name: ", TEXT | B, FIELD, 8); i += text(x + side + 1 + i, y, t->ask, TEXT, FIELD, 32); if (focused() == w) curx = x + side + 1 + i, cury = y; } else if (t->list && focused() == w) curx = -1; nested = 0;
}
static void nnew(struct win *w)
{
	struct notes *t = O(w); char f[120]; int i, fd; if (!t->ask[0]) return; for (i = 0; i < t->n; i++) if (!strcmp(t->p[i].name, t->ask)) { t->sel = i; nshow(w); return; } if (t->n == NN) { say("Fifty notes are the limit of this window."); return; } fmt(f, "%s/%s.txt", t->dir, t->ask); if ((fd = sys(NR_open, f, 1 | 0100 | 0200, 0644)) < 0) { say("This place cannot be written."); return; } sys(NR_close, fd); nkeep(w); nscan(t); for (i = 0; i < t->n; i++) if (!strcmp(t->p[i].name, t->ask)) t->sel = i; t->list = 0; nshow(w);
}
static void ndel(struct win *w) { struct notes *t = O(w); char p[120], m[80]; if (!t->n) return; if (!t->sure) { t->sure = 1; say(fmt(m, "Delete %s? Once more to confirm.", t->p[t->sel].name)); redraw(w); return; } fmt(p, "%s/%s.txt", t->dir, t->p[t->sel].name); w->busy = 0; say(sys(NR_unlink, p) < 0 ? "It cannot be deleted." : "Deleted."); nscan(t); nshow(w); }
static void nokey_(struct win *w, int k)
{
	struct notes *t = O(w); t->at = now; if (t->asking) { if (k == 27) t->asking = 0; else if (k == '\r') { t->asking = 0; nnew(w); } else if (k != '/' && k != '\'' && k != '"' && k != '\\' && !(k == '.' && !t->ask[0]) && !(k == ' ' && !t->ask[0])) typed(t->ask, 30, k); redraw(w); return; }
	if (k == 14) { t->asking = 1; t->ask[0] = 0; t->sure = 0; redraw(w); return; } if (k == 15) { t->list = !t->list; redraw(w); return; }
	if (t->list) { if (k == K_UP || k == K_DOWN) { int s = t->sel + (k == K_UP ? -1 : 1); if (s >= 0 && s < t->n) { nkeep(w); t->sel = s; nshow(w); } } else if (k == K_DEL || k == 'd') ndel(w); else if (k == '\r' || k == 9 || k == 27 || k == K_RIGHT) t->list = 0, t->sure = 0; redraw(w); return; }
	t->sure = 0; if (k == 18 || !t->n) return; if (k == 27 && !t->e.asking && !t->e.m->p.n) { t->list = 1; redraw(w); return; } ekey(w, k);
}
static void nomouse(struct win *w, int what, int x, int y)
{
	struct notes *t = O(w); int h, side = w->w > 50 ? 18 : 12; t->at = now; if (what == MOVE || what == UP) { if (x >= side && t->n && !t->list) emouse(w, what, x - side, y); return; } if (what == WHEELUP || what == WHEELDOWN) { if (x < side) { t->list = 1; nokey_(w, what == WHEELUP ? K_UP : K_DOWN); } else if (t->n) emouse(w, what, x - side, y); return; }
	h = probe(w, x, y); t->asking = 0; if (h != 21) t->sure = 0; if (h == 20) { nokey_(w, 14); return; } if (h == 21) { ndel(w); return; } if (h >= 100 && x < side) { nkeep(w); t->sel = h - 100; t->list = 0; nshow(w); return; } t->list = 0; if (!t->n || x < side) { redraw(w); return; } if (h == 1) ekey(w, 19); else if (h == 3) copy_(w, 0); else if (h == 4) ekey(w, 22); else if (h == 9) ask_find(w); else emouse(w, what, x - side, y); redraw(w);
}
static void notick(struct win *w) { if (w->busy && now - O(w)->at > 3000) { nkeep(w); redraw(w); } }
static void noclose(struct win *w) { nkeep(w); giveback(O(w)->e.b, O(w)->e.room); giveback(w->data, 8192); }
const struct app app_notes = { "Notes", 76, 20, noopen, nodraw, nokey_, nomouse, notick, noclose };
