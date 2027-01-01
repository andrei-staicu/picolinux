/* irc: talks on IRC.   irc SERVER[:PORT] NAME [#CHANNEL]
 * What is typed goes to the channel. /join #x  /msg WHO TEXT  /me TEXT  /nick NAME  /names  /topic  /part  /quit; PageUp and PageDown look back.
 * It answers the questions of the server, takes another name when yours is taken, and calls again when the line breaks. Not encrypted. */
#include <net.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <pico.h>
#define OLD 100
#define LONG 400
static char host[64], nick[32], want[32], chan[64], in[1100], typed[LONG + 1]; static char *old[OLD]; static int port = 6667, fd = -1, nin, skip, ntyped, W = 80, H = 24, tty, in_, back, total, tries; static unsigned heard, asked, again;

static int wide(const char *s) { int n = 0; for (; *s; s++) n += (*s & 0xc0) != 0x80; return n; }
static int rows(const char *s) { int w = wide(s); return w ? (w + W - 1) / W : 1; }
static void bottom(void)
{
	const char *s = typed; int n; if (!tty) return; printf("\033[%d;1H\033[7m\033[K %s on %s%s%s%s \033[0m\033[%d;1H\033[K", H - 1, nick, host, chan[0] ? "  " : "", chan, fd < 0 ? "  (not connected)" : back ? "  (looking back, PageDown)" : "", H);
	n = wide(s); while (n > W - 3) { s++; while ((*s & 0xc0) == 0x80) s++; n--; } printf("> %s", s); fflush(stdout);
}
static void page(void)	/* all again */
{ int i, y = H - 2, from = total - back; if (!tty) return; printf("\033[r\033[2J"); for (i = from - 1; i >= 0 && i >= total - OLD && y > 0; i--) { const char *s = old[i % OLD]; int r = rows(s); if (!s) break; y -= r; if (y < 0) break; printf("\033[%d;1H%s", y + 1, s); } printf("\033[1;%dr", H - 2); bottom(); }
static void show(const char *a, const char *b, const char *c)	/* a line; what could command the terminal, and colours, are left out */
{
	char l[LONG + 120], *o = l; const char *p[3]; int i; p[0] = a; p[1] = b; p[2] = c;
	for (i = 0; i < 3; i++) { const unsigned char *s = (const unsigned char *)p[i]; for (; s && *s && o < l + sizeof l - 5; s++) { if (*s == 3) { int k; for (k = 0; k < 2 && s[1] >= '0' && s[1] <= '9'; k++) s++; if (s[1] == ',' && s[2] >= '0' && s[2] <= '9') for (s++, k = 0; k < 2 && s[1] >= '0' && s[1] <= '9'; k++) s++; continue; } if (*s < 32 || *s == 127) continue; if (*s < 128) { *o++ = *s; continue; } { int n = *s >= 0xf0 ? 4 : *s >= 0xe0 ? 3 : 2, k; for (k = 1; k < n && (s[k] & 0xc0) == 0x80; k++) ; if (*s < 0xc2 || *s > 0xf4 || k < n || (*s == 0xc2 && s[1] < 0xa0)) { *o++ = '?'; continue; } memcpy(o, s, n); o += n; s += n - 1; } } } *o = 0;
	free(old[total % OLD]); old[total % OLD] = strdup(l); total++; if (!tty) { puts(l); fflush(stdout); return; } if (back) { back++; if (back > OLD - 1) back = OLD - 1; return; } printf("\033[%d;1H\n%s", H - 2, l); bottom();
}
static void tell(const char *a, const char *b, const char *c, const char *d) { char l[520]; int n = snprintf(l, 510, "%s%s%s%s", a, b, c, d), i; if (fd < 0) return; if (n > 508) n = 508; while (n && (l[n] & 0xc0) == 0x80 && n == 508) n--; for (i = 0; i < n; i++) if (l[i] == '\r' || l[i] == '\n') l[i] = ' '; l[n++] = '\r'; l[n++] = '\n'; if (write(fd, l, n) != n) { close(fd); fd = -1; } }
static void leave(int r) { if (fd >= 0) close(fd); if (tty) { unsigned t[15]; printf("\033[r\033[?25h\033[?1049l"); fflush(stdout); ioctl(0, 0x5401, t); t[0] |= 0x500; t[3] |= 11; ioctl(0, 0x5404, t); } exit(r); }
static void call(void) { char t[64]; sprintf(t, "%d", port); show("calling ", host, " .."); nin = skip = in_ = 0; fd = net_connect(host, port); if (fd < 0) { again = millis() + 10000 * (tries < 6 ? ++tries : 6); show("nobody answers; again in a while", "", ""); bottom(); return; } heard = millis(); asked = 0; tell("NICK ", nick, "", ""); tell("USER ", want, " 0 * :", want); bottom(); }
static int same(const char *a, const char *b) { return !strcasecmp(a, b); }
static void line(char *l)
{
	char who[40], *cmd, *a[6], *p, *e; int n = 0, k; who[0] = 0; if (*l == '@') { l = strchr(l, ' '); if (!l) return; while (*l == ' ') l++; } if (*l == ':') { p = strchr(l, ' '); if (!p) return; *p = 0; if ((e = strchr(l, '!'))) *e = 0; strncpy(who, l + 1, 39); l = p + 1; } while (*l == ' ') l++;
	cmd = l; if ((p = strchr(l, ' '))) *p++ = 0; else p = l + strlen(l); while (n < 5) { while (*p == ' ') p++; if (!*p) break; if (*p == ':') { a[n++] = p + 1; break; } a[n++] = p; if (!(p = strchr(p, ' '))) break; *p++ = 0; } for (k = n; k < 6; k++) a[k] = ""; k = atoi(cmd);
	if (!strcmp(cmd, "PING")) { tell("PONG :", a[0], "", ""); return; } if (!strcmp(cmd, "PONG")) return;
	if (!strcmp(cmd, "PRIVMSG") || !strcmp(cmd, "NOTICE")) { char h[100]; int me = same(a[0], nick); if (a[1][0] == 1) { if (strncmp(a[1] + 1, "ACTION ", 7)) return; snprintf(h, 99, "%s* %s ", me ? "(to you) " : "", who); show(h, a[1] + 8, ""); return; } if (!who[0] || strchr(who, '.')) { show("-- ", a[1], ""); return; } snprintf(h, 99, me ? "*%s* " : same(a[0], chan) ? "<%s> " : "<%s %s> ", who, a[0]); show(h, a[1], ""); return; }
	if (!strcmp(cmd, "JOIN")) { if (same(who, nick)) { strncpy(chan, a[0], 63); show("you are in ", a[0], ""); bottom(); } else show(who, " comes", ""); return; } if (!strcmp(cmd, "PART")) { if (same(who, nick)) { if (same(chan, a[0])) chan[0] = 0; show("you have left ", a[0], ""); } else show(who, " leaves ", a[0]); return; } if (!strcmp(cmd, "QUIT")) { show(who, " is gone: ", a[0]); return; }
	if (!strcmp(cmd, "KICK")) { if (same(a[1], nick)) { chan[0] = 0; show("you were sent out of ", a[0], ""); show("   ", a[2], ""); } else show(a[1], " was sent out by ", who); return; } if (!strcmp(cmd, "NICK")) { if (same(who, nick)) { strncpy(nick, a[0], 31); show("you are ", nick, " now"); bottom(); } else show(who, " is now ", a[0]); return; }
	if (!strcmp(cmd, "TOPIC")) { show(who, " says what it is about: ", a[1]); return; } if (!strcmp(cmd, "ERROR")) { show("the server: ", a[0], ""); return; }
	if (k == 433 || k == 436 || k == 432) { if (in_) { show("this name is not free: ", a[1], ""); return; } if (strlen(nick) > 28) { show("no free name was found", "", ""); return; } if (k == 432) strcpy(nick, "guest"); strcat(nick, "_"); tell("NICK ", nick, "", ""); return; }
	if (k == 1) { in_ = 1; tries = 0; strncpy(nick, a[0], 31); show("-- ", a[1], ""); if (chan[0]) tell("JOIN ", chan, "", ""); bottom(); return; } if (k == 332) { show("about: ", a[2], ""); return; } if (k == 353) { show("here: ", a[3], ""); return; } if (k == 372 || k == 375 || k == 376 || (k > 1 && k < 10) || (k > 249 && k < 267) || k == 333 || k == 366) return; if (k >= 400 && k < 600) { show("-- ", a[n > 1 ? n - 1 : 0], n > 2 ? "" : ""); return; }
}
static void said(void)
{
	char *t = typed, *w; if (!*t) return; if (*t != '/' || t[1] == '/') { if (*t == '/') t++; if (!chan[0] || fd < 0) { show("no channel yet: /join #name", "", ""); return; } tell("PRIVMSG ", chan, " :", t); { char h[40]; snprintf(h, 39, "<%s> ", nick); show(h, t, ""); } return; }
	t++; if ((w = strchr(t, ' '))) *w++ = 0; else w = t + strlen(t); while (*w == ' ') w++;
	if (!strcmp(t, "quit") || !strcmp(t, "q")) { tell("QUIT :", *w ? w : "PicoLinux", "", ""); usleep(300000); leave(0); } else if (!strcmp(t, "join") || !strcmp(t, "j")) { char c[64]; if (!*w) { show("/join #name", "", ""); return; } snprintf(c, 63, "%s%s", *w == '#' || *w == '&' ? "" : "#", w); tell("JOIN ", c, "", ""); } else if (!strcmp(t, "part")) tell("PART ", *w ? w : chan, "", "");
	else if (!strcmp(t, "msg")) { char *m = strchr(w, ' '); if (!m) { show("/msg WHO TEXT", "", ""); return; } *m++ = 0; tell("PRIVMSG ", w, " :", m); show("to *", w, "* "); show("   ", m, ""); } else if (!strcmp(t, "me")) { char h[40]; if (!chan[0]) return; snprintf(h, 39, "* %s ", nick); { char a[LONG + 20]; snprintf(a, sizeof a, "\1ACTION %s\1", w); tell("PRIVMSG ", chan, " :", a); } show(h, w, ""); }
	else if (!strcmp(t, "nick")) tell("NICK ", w, "", ""); else if (!strcmp(t, "names")) tell("NAMES ", chan, "", ""); else if (!strcmp(t, "topic")) tell("TOPIC ", chan, *w ? " :" : "", w); else show("/join /msg /me /nick /names /topic /part /quit", "", "");
}
static int key(void)	/* 1: a line is ready */
{
	unsigned char c; struct pollfd p = { 0, POLLIN, 0 }; if (read(0, &c, 1) != 1) { if (fd >= 0) tell("QUIT :PicoLinux", "", "", ""); usleep(300000); leave(0); } if (tty && c == 3) { tell("QUIT :PicoLinux", "", "", ""); usleep(300000); leave(0); } if (c == '\r' || c == '\n') return 1;
	if (c == 27) { int d = 0; if (poll(&p, 1, 40) > 0 && read(0, &c, 1) == 1 && c == '[') while (poll(&p, 1, 40) > 0 && read(0, &c, 1) == 1 && c < '@') if (!d) d = c; if (c == '~' && (d == '5' || d == '6')) { int keep = total < OLD ? total : OLD; back += d == '5' ? H / 2 : -H / 2; if (back > keep - 1) back = keep - 1; if (back < 0) back = 0; page(); } return 0; }
	if (c == 8 || c == 127) { while (ntyped && (typed[ntyped - 1] & 0xc0) == 0x80) ntyped--; if (ntyped) ntyped--; } else if (c == 21) ntyped = 0; else if (c >= 32 && ntyped < LONG) typed[ntyped++] = c; typed[ntyped] = 0; if (poll(&p, 1, 0) <= 0) bottom(); return 0;
}
int main(int argc, char **argv)
{
	char *c; unsigned short z[4]; if (argc < 3 || strlen(argv[1]) > 63 || strlen(argv[2]) > 24 || strchr(argv[2], ' ')) { printf("usage: irc SERVER[:PORT] NAME [#CHANNEL]     irc irc.libera.chat picouser #test\n"); return 1; } strcpy(host, argv[1]); if ((c = strchr(host, ':'))) *c = 0, port = atoi(c + 1); strcpy(nick, argv[2]); strcpy(want, nick); if (argc > 3) snprintf(chan, 63, "%s%s", argv[3][0] == '#' ? "" : "#", argv[3]);
	tty = isatty(0) && isatty(1); if (tty) { unsigned t[15]; ioctl(0, 0x5401, t); t[0] &= ~0x500; t[3] &= ~11; ioctl(0, 0x5404, t); if (!ioctl(1, 0x5413, z) && z[0] > 4 && z[1] > 20) H = z[0], W = z[1]; printf("\033[?1049h"); page(); } call();
	for (;;) {
		struct pollfd p[2] = { { 0, POLLIN, 0 }, { fd, POLLIN, 0 } }; int r = poll(p, fd >= 0 ? 2 : 1, 1000), i;
		if (tty && !ioctl(1, 0x5413, z) && z[0] > 4 && z[1] > 20 && (z[0] != H || z[1] != W)) H = z[0], W = z[1], page();
		if (r > 0 && p[0].revents && key()) { said(); ntyped = typed[0] = 0; bottom(); }
		if (fd >= 0 && r > 0 && p[1].revents) { r = read(fd, in + nin, sizeof in - 1 - nin); if (r <= 0) { close(fd); fd = -1; } else { heard = millis(); asked = 0; nin += r; for (;;) { in[nin] = 0; c = memchr(in, '\n', nin); if (!c) break; i = c - in + 1; *c = 0; if (c > in && c[-1] == '\r') c[-1] = 0; if (!skip) line(in); skip = 0; if (fd < 0) break; memmove(in, in + i, nin - i); nin -= i; } if (nin >= (int)sizeof in - 1) nin = 0, skip = 1; } }	/* a line that is too long for any server: it goes */
		if (fd >= 0 && millis() - heard > 90000 && !asked) tell("PING :", host, "", ""), asked = 1; if (fd >= 0 && millis() - heard > 150000) { close(fd); fd = -1; }
		if (fd < 0 && !again) { show("the line broke; calling again", "", ""); again = millis() + 3000; bottom(); } if (fd < 0 && again && (int)(millis() - again) >= 0) { again = 0; strcpy(nick, want); call(); } if (fd >= 0) again = 0;
	}
}
