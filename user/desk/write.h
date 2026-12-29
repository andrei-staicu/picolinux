/* What the Editor and CodeLyne do beyond typing: undo, find and replace, whole lines at once, names that complete themselves,
 * and the way to a definition. Included by apps.c. All of it lives in the rest of the window's own page. */
struct pop { u8 n, sel, miss; u32 at; char s[8][52]; };		/* the names offered; at: where the word begins */
struct undo { u32 pos; u16 n; u8 del, join; };			/* behind the text that was cut; join: goes together with the one before */
struct more { u32 un, re, max; struct pop p; char find[40], with[40]; u8 log[]; };
static u8 joined, again_;	/* again_: what was undone is done once more */
static void note(struct edit *e, u32 pos, u32 n, int del)	/* n letters are about to be cut at pos, or have been put in there */
{
	struct more *m = e->m; struct undo o; u32 need = (del ? n : 0) + sizeof o, max, p, k; u8 *t; if (!n) return; if (!again_) m->re = 0; max = m->max - m->re;
	if (m->un && !joined && !again_ && n < 5 && e->b[pos] != '\n') { t = m->log + m->un - sizeof o; memcpy(&o, t, sizeof o);
		if (!del && !o.del && o.pos + o.n == pos && e->b[pos] != ' ') { o.n += n; memcpy(t, &o, sizeof o); return; }
		if (del && o.del && (pos + n == o.pos || pos == o.pos) && m->un + n <= m->max) { if (pos == o.pos) memcpy(t, e->b + pos, n); else { memmove(t - o.n + n, t - o.n, o.n); memcpy(t - o.n, e->b + pos, n); } o.pos = pos; o.n += n; memcpy(t + n, &o, sizeof o); m->un += n; return; } }
	if (need > max) { m->un = 0; return; }
	if (m->un + need > max) { for (p = m->un; p; p -= k) { memcpy(&o, m->log + p - sizeof o, sizeof o); k = sizeof o + (o.del ? o.n : 0); if (m->un - p + k + need > max) break; } memmove(m->log, m->log + p, m->un - p); m->un -= p; }	/* the oldest are forgotten */
	if (del) memcpy(m->log + m->un, e->b + pos, n), m->un += n; o = (struct undo){ pos, n, del, joined }; memcpy(m->log + m->un, &o, sizeof o); m->un += sizeof o;
}
static void cut_(struct win *w, u32 a, u32 z) { struct edit *e = E(w); note(e, a, z - a, 1); memmove(e->b + a, e->b + z, e->n - z); e->n -= z - a; e->cur = a; e->mark = ~0u; w->busy = 1; }
static void ins(struct win *w, const char *s, u32 n) { struct edit *e = E(w); u32 a, z; u8 j = joined; sel_(e, &a, &z); if (z) cut_(w, a, z), joined = 1; if (grow(e, n)) { memmove(e->b + e->cur + n, e->b + e->cur, e->n - e->cur); memcpy(e->b + e->cur, s, n); e->n += n; note(e, e->cur, n, 0); e->cur += n; e->mark = ~0u; w->busy = 1; } joined = j; }
static void later(struct edit *e, struct undo u)	/* the change u is about to be undone: kept at the far end of the log, for redo */
{ struct more *m = e->m; u32 need = sizeof u + (u.del ? 0 : u.n); u8 *t; if (m->re == ~0u) return; if (m->un + m->re + need > m->max) { m->re = ~0u; return; } m->re += need; t = m->log + m->max - m->re; memcpy(t, &u, sizeof u); if (!u.del) memcpy(t + sizeof u, e->b + u.pos, u.n); }
static void undo(struct win *w)
{
	struct edit *e = E(w); struct more *m = e->m; struct undo u; if (!m->un) { say("Nothing more to undo."); return; }
	do { m->un -= sizeof u; memcpy(&u, m->log + m->un, sizeof u); if (u.pos + (u.del ? 0 : u.n) > e->n || (u.del && !grow(e, u.n))) { m->un = m->re = 0; return; } if (!u.del) later(e, u); if (u.del) { m->un -= u.n; memmove(e->b + u.pos + u.n, e->b + u.pos, e->n - u.pos); memcpy(e->b + u.pos, m->log + m->un, u.n); later(e, u); e->n += u.n; e->cur = u.pos + u.n; } else { memmove(e->b + u.pos, e->b + u.pos + u.n, e->n - u.pos - u.n); e->n -= u.n; e->cur = u.pos; } } while (u.join && m->un);
	if (m->re == ~0u) m->re = 0; e->mark = ~0u; e->want = ~0u; e->follow = 1; w->busy = 1; redraw(w);
}
static void redo(struct win *w)
{
	struct edit *e = E(w); struct more *m = e->m; struct undo u; const u8 *t; if (!m->re) { say("Nothing more to redo."); return; } again_ = 1;
	do { t = m->log + m->max - m->re; memcpy(&u, t, sizeof u); if (u.pos + (u.del ? u.n : 0) > e->n || (!u.del && !grow(e, u.n))) { m->re = m->un = 0; break; } joined = u.join; m->re -= sizeof u; if (u.del) cut_(w, u.pos, u.pos + u.n); else { e->cur = u.pos; e->mark = ~0u; m->re -= u.n; ins(w, (const char *)t + sizeof u, u.n); } if (m->re) memcpy(&u, m->log + m->max - m->re, sizeof u); } while (m->re && u.join);
	again_ = joined = 0; e->mark = ~0u; e->want = ~0u; e->follow = 1; redraw(w);
}
/* ---- find and replace; capitals do not matter ---- */
static int low(int c) { return c >= 'A' && c <= 'Z' ? c | 32 : c; }
static int here(struct edit *e, u32 p, u32 l) { u32 i; if (!l || p + l > e->n) return 0; for (i = 0; i < l; i++) if (low(e->b[p + i]) != low(e->m->find[i])) return 0; return 1; }
static int seek(struct win *w, u32 p, int way)	/* from p on, around the end */
{
	struct edit *e = E(w); u32 l = strlen(e->m->find), i; e->m->p.miss = 0; for (i = 0; i <= e->n; i++) { if (here(e, p, l)) { e->mark = p; e->cur = p + l; e->follow = 1; e->want = ~0u; return 1; } p = way > 0 ? p >= e->n ? 0 : p + 1 : p ? p - 1 : e->n; }
	e->m->p.miss = l > 0; return 0;
}
static void goline(struct edit *e, int l) { u32 p = 0; while (--l > 0 && p < e->n) p = eol(e, p) + 1; e->cur = p < e->n ? p : e->n; e->mark = ~0u; e->want = ~0u; e->follow = 1; }
static void ask_find(struct win *w) { struct edit *e = E(w); u32 a, z, i; sel_(e, &a, &z); if (z && z - a < 40) { for (i = a; i < z && e->b[i] != '\n'; i++) ; if (i == z) memcpy(e->m->find, e->b + a, z - a), e->m->find[z - a] = 0; } e->asking = 2; e->m->p.miss = 0; redraw(w); }
static void prompt(struct win *w, int k)	/* asking: 2 what to find, 3 what to put there, 4 a line */
{
	struct edit *e = E(w); struct more *m = e->m; char *s = e->asking == 2 ? m->find : e->asking == 3 ? m->with : e->ask; u32 n = strlen(s), l = strlen(m->find), p; int c = 0; char b[40]; redraw(w);
	if (k == 27) { e->asking = 0; m->p.miss = 0; return; } if (e->asking == 4) { if (k == '\r') { e->asking = 0; if (n) goline(e, num(s, NULL)); } else if ((k == 127 || k == 8) && n) s[n - 1] = 0; else if (k >= '0' && k <= '9' && n < 5) s[n] = k, s[n + 1] = 0; return; }
	if (k == 9 || k == K_BTAB) { e->asking ^= 1; return; } if (k == K_UP) { seek(w, e->mark != ~0u && e->mark ? e->mark - 1 : e->cur ? e->cur - 1 : e->n, -1); return; }
	if (k == '\r' || k == K_DOWN || k == 7) { if (k == '\r' && e->asking == 3 && e->mark != ~0u && e->mark + l == e->cur && here(e, e->mark, l)) ins(w, m->with, strlen(m->with)); seek(w, e->cur, 1); return; }
	if (k == 1) { for (p = 0; p < e->n; ) if (here(e, p, l)) { joined = c > 0; cut_(w, p, p + l); joined = 1; ins(w, m->with, strlen(m->with)); p = e->cur; c++; } else p++; joined = 0; e->follow = 1; say(fmt(b, "%d replaced. Ctrl-Z takes it back.", c)); return; }
	if (k == 127 || k == 8) { if (n) s[n - 1] = 0; } else if (k >= 32 && k < 127 && n < 38) s[n] = k, s[n + 1] = 0; else return; if (e->asking == 2) { p = e->mark != ~0u && e->mark < e->cur ? e->mark : e->cur; if (!seek(w, p, 1)) e->cur = p, e->mark = ~0u; }
}
static void dprompt(struct win *w, int x, int y, int cw)
{
	struct edit *e = E(w); int i, f = (cw - 34) / 2; if (f > 24) f = 24; if (f < 6) f = 6; fill(x, y, cw, 1, SIDE);
	if (e->asking == 4) { i = text(x + 1, y, "Go to line ", TEXT | B, SIDE, 12); fill(x + 1 + i, y, 8, 1, FIELD); i += text(x + 2 + i, y, e->ask, TEXT, FIELD, 6); if (focused() == w) curx = x + 2 + i, cury = y; return; }
	for (i = 0; i < 2; i++) { const char *s = i ? e->m->with : e->m->find; int X = x + 7 + i * (f + 8), l = strlen(s), on = e->asking == 2 + i; text(X - 6, y, i ? " With" : " Find", on ? TEXT | B : DIM, SIDE, 5); fill(X, y, f, 1, FIELD); if (l > f - 2) s += l - f + 2, l = f - 2; text(X + 1, y, s, TEXT, FIELD, f - 2); if (on && focused() == w) curx = X + 1 + l, cury = y; }
	text(x + 15 + 2 * f + 1, y, e->m->p.miss ? "not found" : e->asking == 2 ? "Enter: next" : "Ctrl-A: all", e->m->p.miss ? ACCENT | B : DIM, SIDE, cw - 2 * f - 17);
}
/* ---- whole lines: how 0 further in, 1 further out, 2 a comment or not ---- */
static void block(struct win *w, int how)
{
	struct edit *e = E(w); u32 a, z, p, q, k, had; const char *c = ends(e->path, ".c") || ends(e->path, ".h") ? "//" : "#"; u32 l = strlen(c); sel_(e, &a, &z); if (!(had = z)) a = z = e->cur; a = bol(e, a); if (had && e->b[z - 1] == '\n') z--;
	#define BLANKS(p) for (q = p; q < e->n && (e->b[q] == ' ' || e->b[q] == '\t'); q++)
	BLANKS(a) ; if (how == 2 && q + l <= e->n && !strncmp(e->b + q, c, l)) how = 3; joined = 0;
	for (p = bol(e, z); ; p = bol(e, p - 1)) { u32 before = e->n; BLANKS(p) ; if (how == 1) { for (k = 0; k < 4 && p + k < q && e->b[p + k] == ' '; k++) ; if (!k && q > p) k = 1; if (k) cut_(w, p, p + k); } else if (how == 3) { if (q + l <= e->n && !strncmp(e->b + q, c, l)) cut_(w, q, q + l + (q + l < e->n && e->b[q + l] == ' ')); } else if (q < e->n && e->b[q] != '\n') { e->cur = p; e->mark = ~0u; if (how) ins(w, l == 1 ? "# " : "// ", l + 1); else ins(w, "    ", 4); } if (e->n != before) joined = 1; z += e->n - before; if (p <= a) break; }
	joined = 0; if (z < a || z > e->n) z = a; e->cur = z; e->mark = had ? a : ~0u; if (had && z < e->n) e->cur++; e->follow = 1; e->want = ~0u; redraw(w);
}
/* ---- names: those of the file, of its modules, and of PicoLyne ---- */
static const char lang[] =
	"abs(x)\0acos(x)\0all(list)\0analog(26)  volts on pin 26, 27 or 28\0any(list)\0append(file, text)\0arg(1)  a word of the command line\0args()\0asin(x)\0atan(x)\0atan2(y, x)\0bin(n)\0break\0button  the BOOTSEL button\0"
	"ceil(x)\0chr(n)\0continue\0cos(x)\0def name(a, b=1):\0degrees\0elif \0else:\0enumerate(list)\0eof()\0every 10 s:\0exists(file)\0except:\0exp(x)\0fetch(url)  what a server answers\0fetched()  the answer of start_fetch\0float(x)\0floor(x)\0for i in range(10):\0forever:\0"
	"global \0hex(n)\0hypot(x, y)\0i2c_read(0x76, 0xd0, 1)  address, register, count\0i2c_write(0x76, [0xf4, 0x27])\0import \0input(\"Name? \")\0int(x)\0json(text, \"main.temp\")  one value, as a text\0led on\0len(x)\0list(100, 0)\0log(x)\0log10(x)\0log2(x)\0"
	"max(a, b)\0micros()\0millis()  since the start\0min(a, b)\0ord(c)\0output(command)  what it prints\0path()  what the browser asked for\0pin 15 on\0pixels(2, [0xff0000])  WS2812 lights\0print \0pulse(14, 1, 30000)  how long, in microseconds\0pwm(15, 1000, 50)  pin, hertz, percent\0"
	"query(\"name\")  of /set?name=5\0random(1, 6)\0range(10)\0raise \"text\"\0read(file)\0receive()  from the serial port\0record Name:\0repeat 5:\0reply \"text\"\0return \0reversed(list)\0round(x)\0run(command)\0send \"text\"\0serial(9600)  pins 0 and 1\0servo(15, 90)  pin, degrees\0sin(x)\0sorted(list)\0sqrt(x)\0"
	"start_fetch(url)\0stop\0str(x)\0sum(list)\0tan(x)\0temp()  of the chip\0time(\"%H:%M\")\0toggle\0true\0false\0try:\0wait 0.5 s\0when pin 14 falls:\0when request \"/light\":\0while \0write(file, text)\0zip(a, b)\0";
static const char ways[] = "append(x)\0center(n)\0clear()\0copy()\0count(x)\0endswith(x)\0extend(list)\0find(x)\0get(key, 0)\0index(x)\0insert(0, x)\0isdigit()\0isnumber()\0items()\0join(list)\0keys()\0ljust(n)\0lower()\0lstrip()\0pop()\0remove(x)\0replace(a, b)\0reverse()\0rjust(n)\0rstrip()\0sort()\0split()\0splitlines()\0startswith(x)\0strip()\0upper()\0values()\0";
static u32 wlen(const char *s) { u32 n = 0; while (letter(s[n])) n++; return n; }
static void offer(struct pop *p, const char *s, u32 l, u32 name) { int i; if (p->n == 8) return; if (l > 51) l = 51; if (name > l) return; for (i = 0; i < p->n; i++) if (!strncmp(p->s[i], s, name) && !letter(p->s[i][name])) return; memcpy(p->s[p->n], s, l); p->s[p->n++][l] = 0; }
static u32 defined(const char *b, u32 k, u32 n) { while (k < n && b[k] == ' ') k++; return k + 5 < n && !strncmp(b + k, "def ", 4) ? k + 4 : k + 8 < n && !strncmp(b + k, "record ", 7) ? k + 7 : 0; }	/* where the name begins that this line defines */
static void gather(struct pop *p, const char *b, u32 n, const char *pre, u32 l, int all)	/* first what is defined, with its brackets, then all other words */
{
	u32 i, k, u, e; for (i = 0; i < n; i++) { if ((k = defined(b, i, n)) && k + l <= n && !strncmp(b + k, pre, l)) { for (u = k; u < n && letter(b[u]); u++) ; e = u; if (e < n && b[e] == '(') { while (e < n && b[e] != ')' && b[e] != '\n') e++; if (e < n && b[e] == ')') e++; } if (b + k != pre) offer(p, b + k, e - k, u - k); } while (i < n && b[i] != '\n') i++; }
	if (all) for (i = 0; i < n; ) if (b[i] == '#') while (i < n && b[i] != '\n') i++; else if (b[i] == '"' || b[i] == '\'') { char q = b[i++]; while (i < n && b[i] != q && b[i] != '\n') i++; i++; } else if (letter(b[i])) { for (u = i; u < n && letter(b[u]); u++) ; if (u - i > l && (b[i] < '0' || b[i] > '9') && b + i != pre && !strncmp(b + i, pre, l)) offer(p, b + i, u - i, u - i); i = u; } else i++;
}
static int module(struct edit *e, const char *n, u32 l, char *path)	/* the file of a module: beside this one, then where PicoLyne looks */
{ int i; struct stat64 st; char m[32]; if (!l || l > 24) return 0; memcpy(m, n, l); memcpy(m + l, ".lyne", 6); for (i = 0; i < 3; i++) { if (i) join(path, i == 1 ? "/usr/local/lib/lyne" : "/usr/share/lyne", m); else { u32 d = last_(e->path) - e->path; if (!d) continue; memcpy(path, e->path, d); memcpy(path + d, m, l + 6); } if (sys(NR_stat64, path, &st) >= 0 && ISREG(st.mode) && st.size < EMAX) return st.size + 1; } return 0; }
static int complete(struct win *w)	/* how many names begin like the word before the cursor */
{
	struct edit *e = E(w); struct pop *p = &e->m->p; u32 a = e->cur, l, d, i; char path[256]; const char *s; int lyne = ends(e->path, ".lyne") || ends(e->path, ".py") || !e->path[0]; p->n = p->sel = 0; while (a && letter(e->b[a - 1])) a--; l = e->cur - a; p->at = a;
	if (a && e->b[a - 1] == '.' && lyne) { for (d = a - 1; d && letter(e->b[d - 1]); d--) ; if ((i = module(e, e->b + d, a - 1 - d, path))) { char *b = get(i); if (b) { long r = load(path, b, i); if (r > 0) gather(p, b, r, e->b + a, l, 0); giveback(b, i); } return p->n; } for (s = ways; *s; s += strlen(s) + 1) if (!strncmp(s, e->b + a, l) && wlen(s) >= l) offer(p, s, strlen(s), wlen(s)); return p->n; }
	if (!l) return 0; gather(p, e->b, e->n, e->b + a, l, 1); if (lyne) for (s = lang; *s; s += strlen(s) + 1) if (!strncmp(s, e->b + a, l)) offer(p, s, strlen(s), wlen(s)); return p->n;
}
static void take(struct win *w)	/* the chosen name instead of the word */
{ struct edit *e = E(w); struct pop *p = &e->m->p; char b[56]; const char *s = p->s[p->sel]; u32 n = wlen(s); p->n = 0; memcpy(b, s, n); if (s[n] == '(') { b[n++] = '('; if (s[n] == ')') b[n++] = ')'; } else if (s[n] == ':') b[n++] = ':'; else if (s[n] == ' ' && s[n + 1] != ' ') b[n++] = ' '; if (e->cur < e->n && b[n - 1] == '(' && e->b[e->cur] == '(') n--; if (e->cur > p->at) e->mark = p->at; ins(w, b, n); e->follow = 1; }
static void dpop(struct win *w, int x, int y, int cw, int ch)	/* below the cursor, or above it */
{ struct pop *p = &E(w)->m->p; int i, wd = 12, X = curx - (int)(E(w)->cur - p->at) - 1, Y = cury + 1; if (!p->n || curx < 0) return; for (i = 0; i < p->n; i++) if ((int)strlen(p->s[i]) + 2 > wd) wd = strlen(p->s[i]) + 2; if (wd > cw - 2) wd = cw - 2; if (X + wd > x + cw) X = x + cw - wd; if (X < x) X = x; if (Y + p->n > y + ch) Y = cury - p->n; for (i = 0; i < p->n; i++) { int on = i == p->sel, n = wlen(p->s[i]); fill(X, Y + i, wd, 1, on ? ACCENT : FIELD); text(X + 1, Y + i, p->s[i], on ? WHITE : DIM, -1, wd - 2); text(X + 1, Y + i, p->s[i], on ? WHITE | B : TEXT | B, -1, n < wd - 2 ? n : wd - 2); } }
static void define(struct win *w)	/* to the line that defines the word under the cursor */
{
	struct edit *e = E(w); u32 a = e->cur, z, i, k, l, d, first = ~0u; char path[256], n[40]; const char *s; while (a && letter(e->b[a - 1])) a--; for (z = e->cur; z < e->n && letter(e->b[z]); z++) ; l = z - a; if (!l || l > 38) { say("Put the cursor on a name first."); return; } memcpy(n, e->b + a, l); n[l] = 0;
	#define NAMED(k) (!strncmp(e->b + (k), n, l) && !letter(e->b[(k) + l]))
	if (a && e->b[a - 1] == '.') { for (d = a - 1; d && letter(e->b[d - 1]); d--) ; if (module(e, e->b + d, a - 1 - d, path)) goto other; } e->b[e->n] = 0;	/* there is always room for one more */
	for (i = 0; i < e->n; i++) { if ((k = defined(e->b, i, e->n)) && NAMED(k)) goto found; for (k = i; e->b[k] == ' '; k++) ; if (first == ~0u && NAMED(k)) { for (d = k + l; e->b[d] == ' '; d++) ; if (e->b[d] == '=' && e->b[d + 1] != '=') first = k; } while (i < e->n && e->b[i] != '\n') i++; }
	if (first != ~0u) { k = first; goto found; } if (module(e, n, l, path)) { n[0] = 0; goto other; } for (s = lang; *s; s += strlen(s) + 1) if (!strncmp(s, n, l) && !letter(s[l])) { say(s); return; } say("It is not defined in this file."); return;
found:	e->cur = k + l; e->mark = k; e->follow = 1; e->want = ~0u; redraw(w); return;
other:	{ struct win *v = w->app == APP_CODE ? w : launch(APP_CODE, path); if (!v) return; if (v == w) code_open(w, path); e = E(v); e->b[e->n] = 0; if (strcmp(e->path, path)) return; if (n[0]) for (i = 0; i < e->n; i++) { if ((k = defined(e->b, i, e->n)) && NAMED(k)) { w = v; goto found; } while (i < e->n && e->b[i] != '\n') i++; } redraw(v); }
}
