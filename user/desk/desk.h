/* desktop: a graphical desktop made of character cells, for any terminal with 256 colours. A program of its own:
 * nothing of it is in memory while it does not run. */
#include "../pico.h"
typedef struct { u16 ch; u8 fg, bg; } cell;	/* ch: a character below U+3000, and: */
#define BOLD 0x4000
#define LINE 0x8000	/* underlined */
#define B 0x100		/* added to a colour of text(): bold */
#define CHAR(c) ((c) & 0x3fff)
#define HALF 0x2580	/* the upper half: fg above, bg below */
#define SHADE 128	/* every colour has a darker one this much further on */
/* colours: 0..15 belong to programs in terminal windows; then those of the theme; the wallpaper's; a cube of 4 x 4 x 4 */
enum { BAR = 16, BARTEXT, FRAME, FRAMETEXT, IDLE, IDLETEXT, PAGE, TEXT, DIM, FIELD, SELECT, SELTEXT, ACCENT, DEEP, LEAF, AMBER, SKY, WHITE, INK, DOCK, GREY, BLUSH, SIDE, STEEL, WALL = 40, BERRY = 52, CUBE = 64 };
extern int blocks, mac;	/* 0 find out, 1 as the terminal of macOS draws them, 2 exact; mac: the first is so */
extern int W, H, theme, wallpaper, rows0;	/* the screen; 0 dark, 1 light */
extern u32 sent, now;	/* bytes to the terminal; milliseconds */
/* drawing: only what the clip lets through, and only into the rows being painted */
struct box { short x, y, w, h; }; extern struct box clip;
void put(int x, int y, u32 ch, int fg, int bg);	/* bg below 0: what is there stays */
int text(int x, int y, const char *s, int fg, int bg, int max);	/* returns the columns used */
void fill(int x, int y, int w, int h, int bg);
void dot(int x, int y2, int c);			/* half a cell */
void shadow(int x, int y, int w, int h); void rounded(int x, int y, int w, int h, int top, int bottom);
void dirty(int x, int y, int w, int h);
void button(int x, int y, const char *s, int on);	/* " text " */
u32 plain(u32 c);
char *fmt(char *b, const char *f, ...);		/* %s %d %c, with width and '-'; returns b */
/* memory in pages from the system */
void *get(u32 n); void giveback(void *p, u32 n);
/* windows */
enum { APP_TERM, APP_FILES, APP_EDIT, APP_MON, APP_PINS, APP_PICS, APP_CODE, APP_SET, APP_WEB, APP_PLOT, APP_STORE, APP_NEWS, APP_CAL, APP_CALC, APP_NOTES, NAPPS };
struct win { short x, y, w, h; struct box was; u8 used, app, min, max, busy; char title[36]; void *data; };	/* w and h with the title and without the shadow */
struct app { const char *name; short w, h; int (*open)(struct win *, const char *arg); void (*draw)(struct win *, int x, int y, int w, int h); void (*key)(struct win *, int k); void (*mouse)(struct win *, int what, int x, int y); void (*tick)(struct win *); void (*close)(struct win *); };
extern const struct app *const app[NAPPS]; extern const struct app app_term, app_files, app_edit, app_mon, app_pins, app_pics, app_code, app_set, app_web, app_plot, app_store, app_news, app_cal, app_calc, app_notes;
enum { DOWN = 1, MOVE, UP, WHEELUP, WHEELDOWN, TWICE };
struct win *launch(int app, const char *arg); void redraw(struct win *w); void shut(struct win *w); void retitle(struct win *w, const char *t); struct win *focused(void); void say(const char *msg);
int dock_h(void); void set_theme(int t); void all(void); void quit(void);
void icon(int x, int y, int app, int size);	/* 0: 8 by 4, 1: 4 by 2, 2: 6 by 3 */
int ends(const char *s, const char *with); void keep_settings(void); int put_file(const char *path, const char *b, u32 n);
#define inner_w(w) ((w)->w)
#define inner_h(w) ((w)->h - 1)
/* keys above the characters */
enum { K_UP = 0x10000, K_DOWN, K_RIGHT, K_LEFT, K_HOME, K_END, K_PGUP, K_PGDN, K_INS, K_DEL, K_F1, K_F12 = K_F1 + 11, K_BTAB, K_SHIFT = 0x20000, K_ALT = 0x40000, K_CTRL = 0x80000 };
/* what the board says; -1 or 0 when it says nothing */
struct facts { int temp, cpu, mem, total, wifi, up; char clock[8], date[16], net[40], ip[20]; }; extern struct facts f;
int level(u32 pin); extern int pasting, curx, cury;
void clip_put(const char *b, u32 n); u32 clip_get(const char **b);	/* what was copied last, in the editors and in terminals */
/* terminal windows are fed from here */
struct win *term_run(const char *cmd, const char *title); int term_fd(struct win *w); int term_dead(struct win *w); int term_find(struct win *w, const char *file, char *msg, int max);	/* the line that a message FILE:LINE: .. is about, or 0 */
#define CODE_NAME "CodeLyne"
/* its output is a terminal window inside of its own: the one that is fed, and the one that has the keys */
struct win *code_out(struct win *w); struct win *code_focus(struct win *w); void code_done(struct win *out); int unsaved(struct win *w); void code_open(struct win *w, const char *path);
 void term_feed(struct win *w);
int plot_fd(struct win *w); void plot_feed(struct win *w); void plot_run(struct win *w, const char *cmd); int centidegrees(void), volts(int pin);	/* millivolts */
