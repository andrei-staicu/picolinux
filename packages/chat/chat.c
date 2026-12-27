/* chat: a room for everyone on the network. chat [PORT], then from any computer: nc pico.local 7000 */
#include <net.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define MOST 5
static struct man { int fd, n; char name[17], line[300]; } man[MOST];
static void tell(struct man *but, const char *a, const char *b, const char *c)
{
	char t[360]; int i, l = snprintf(t, sizeof t, "%s%s%s\n", a, b, c); if (l > 359) l = 359;
	for (i = 0; i < MOST; i++) if (man[i].fd > 0 && man[i].name[0] && &man[i] != but) write(man[i].fd, t, l);
	fputs(t, stdout); fflush(stdout);
}
static void said(struct man *m, char *s)
{
	int i; char *p; for (p = s; *p; p++) if ((unsigned char)*p < 32 || *p == 127) *p = ' ';	/* nothing that moves the cursor of others */
	while (*s == ' ') s++; for (i = strlen(s); i && s[i - 1] == ' '; ) s[--i] = 0; if (!*s) return;
	if (!m->name[0]) { s[16] = 0; for (i = 0; i < MOST; i++) if (!strcmp(man[i].name, s)) { write(m->fd, "somebody has this name already: ", 32); return; } strcpy(m->name, s); tell(m, "* ", m->name, " comes in"); write(m->fd, "/who shows who is here, /quit leaves\n", 37); return; }
	if (!strcmp(s, "/quit")) { m->n = -1; return; }
	if (!strcmp(s, "/who")) { for (i = 0; i < MOST; i++) if (man[i].fd > 0 && man[i].name[0]) { char who[20]; write(m->fd, who, snprintf(who, sizeof who, "  %s\n", man[i].name)); }; return; }
	{ char who[20]; snprintf(who, sizeof who, "%s: ", m->name); tell(m, who, s, ""); }
}
int main(int c, char **v)
{
	int port = c > 1 ? atoi(v[1]) : 7000, i, n, fd; struct pollfd p[MOST]; char who[24];
	printf("chat: nc pico.local %d\n", port); fflush(stdout);
	for (;;) {
		for (i = 0; i < MOST; i++) p[i].fd = man[i].fd > 0 ? man[i].fd : -1, p[i].events = POLLIN, p[i].revents = 0;
		poll(p, MOST, 250);
		for (i = 0; i < MOST; i++) if (man[i].fd > 0 && p[i].revents) {
			struct man *m = &man[i]; char *e; n = read(m->fd, m->line + m->n, sizeof m->line - 1 - m->n);
			if (n <= 0) m->n = -1; else { m->n += n; m->line[m->n] = 0; while (m->n > 0 && ((e = strchr(m->line, '\n')) || m->n == sizeof m->line - 1)) { int l = e ? e - m->line + 1 : m->n; if (e) *e = 0; said(m, m->line); if (m->n < 0) break; m->n -= l; memmove(m->line, m->line + l, m->n + 1); } }
			if (m->n < 0) { char name[17]; strcpy(name, m->name); close(m->fd); memset(m, 0, sizeof *m); if (name[0]) tell(NULL, "* ", name, " leaves"); }
		}
		for (i = 0; i < MOST && man[i].fd > 0; i++) ;
		if (i == MOST) { if ((fd = net_accept(port, NULL, 0, 0)) > 0) close(fd); fd = -2; } else if ((fd = net_accept(port, who, sizeof who, 0)) == -1) { perror("chat"); return 1; }
		if (fd > 0) { man[i].fd = fd; write(fd, "your name: ", 11); }
	}
}
