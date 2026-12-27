/* mqttd: a small MQTT broker (3.1.1) for sensors, scripts and Home Assistant: mqttd [-p PORT] [-u NAME -P PASSWORD] [-v]
 * Quality 0 and 1 for what comes in, 0 for what goes out; retained messages; + and # in topics; last wills. Five clients, messages up to 2 KB. */
#include <net.h>
#include <pico.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define MOST 5
#define LONG 2300
typedef unsigned char u8;
struct text { struct text *next; int tl, n; u8 d[]; };	/* a topic, and what was said about it */
static struct man { int fd, n, in; unsigned last, alive; u8 *b; struct text *subs, *will; char id[24]; } man[MOST];
static struct text *kept; static int nkept, loud; static const char *user, *pass;
static struct text *text(const u8 *t, int tl, const u8 *d, int n) { struct text *x = malloc(sizeof *x + tl + n); if (x) { x->next = NULL; x->tl = tl; x->n = n; memcpy(x->d, t, tl); memcpy(x->d + tl, d, n); } return x; }
static void wipe(struct text **p) { while (*p) { struct text *x = *p; *p = x->next; free(x); } }
static int fits(const u8 *f, int fl, const u8 *t, int tl)	/* does the topic belong to the filter? */
{
	const u8 *fe = f + fl, *te = t + tl; if (tl && *t == '$' && fl && (*f == '#' || *f == '+')) return 0;
	for (;;) {
		if (f < fe && *f == '#') return 1;
		if (f < fe && *f == '+') { f++; while (t < te && *t != '/') t++; } else while (f < fe && *f != '/' && t < te && *f == *t) f++, t++;
		if (f == fe) return t == te; if (*f != '/') return 0; if (t == te) return fe - f == 2 && f[1] == '#'; if (*t != '/') return 0; f++, t++;
	}
}
static int send_(int fd, const u8 *d, int n) { int r; while (n > 0) { if ((r = write(fd, d, n)) <= 0) return -1; d += r; n -= r; } return 0; }
static void deliver(struct man *m, const u8 *t, int tl, const u8 *d, int n, int old)
{
	u8 h[8]; int k = 0, l = 2 + tl + n; h[k++] = 0x30 | old; do { h[k++] = (l & 127) | (l > 127) << 7; l >>= 7; } while (l); h[k++] = tl >> 8; h[k++] = tl; if (send_(m->fd, h, k) || send_(m->fd, t, tl) || send_(m->fd, d, n)) m->n = -1;
}
static void publish(const u8 *t, int tl, const u8 *d, int n, int keep)
{
	int i; struct text *s, **p;
	if (loud) { printf("%.*s %.*s\n", tl, (const char *)t, n > 60 ? 60 : n, (const char *)d); fflush(stdout); }
	if (keep) { for (p = &kept; *p && ((*p)->tl != tl || memcmp((*p)->d, t, tl)); p = &(*p)->next) ; if (*p) { s = *p; *p = s->next; free(s); nkept--; } if (n && nkept < 40 && (s = text(t, tl, d, n))) s->next = kept, kept = s, nkept++; }
	for (i = 0; i < MOST; i++) if (man[i].fd > 0 && man[i].in && man[i].n >= 0) for (s = man[i].subs; s; s = s->next) if (fits(s->d, s->tl, t, tl)) { deliver(&man[i], t, tl, d, n, 0); break; }
}
static void leave(struct man *m, int proper) { struct text *w = m->will; m->will = NULL; close(m->fd); wipe(&m->subs); free(m->b); memset(m, 0, sizeof *m); if (w && !proper) publish(w->d, w->tl, w->d + w->tl, w->n, 0); free(w); }
static int field(u8 **p, u8 *e, u8 **t) { int n; if (e - *p < 2) return -1; n = (*p)[0] << 8 | (*p)[1]; if (e - *p < 2 + n) return -1; *t = *p + 2; *p += 2 + n; return n; }
static int same(const char *s, const u8 *t, int n) { return s && n == (int)strlen(s) && !memcmp(s, t, n); }
static int packet(struct man *m, u8 *p, int n)	/* -1: this client has to go, -2: it says goodbye */
{
	int type = p[0] >> 4, f = p[0] & 15, k, id; u8 *e = p + n, *t, *d; p++; while (*p++ & 128) ;
	if (!m->in && type != 1) return -1;
	switch (type) {
	case 1: {	/* CONNECT */
		int fl, a, b, code = 0; u8 *w, *x; if (m->in || (k = field(&p, e, &t)) < 0 || e - p < 4) return -1; if (k != 4 || memcmp(t, "MQTT", 4) || p[0] != 4) { static const u8 no[] = { 0x20, 2, 0, 1 }; send_(m->fd, no, 4); return -1; }
		fl = p[1]; m->alive = (p[2] << 8 | p[3]) * 1500; p += 4; if ((k = field(&p, e, &t)) < 0) return -1; snprintf(m->id, sizeof m->id, "%.*s", k, (const char *)t);
		if (k) for (a = 0; a < MOST; a++) if (&man[a] != m && man[a].fd > 0 && !strcmp(man[a].id, m->id)) leave(&man[a], 0);	/* the same one again: the old connection is dead */
		if (fl & 4) { if ((a = field(&p, e, &w)) < 0 || (b = field(&p, e, &x)) < 0) return -1; m->will = text(w, a, x, b); }
		a = b = -1; if (fl & 128 && (a = field(&p, e, &w)) < 0) return -1; if (fl & 64 && (b = field(&p, e, &x)) < 0) return -1;
		if (user && !(a >= 0 && b >= 0 && same(user, w, a) && same(pass, x, b))) code = 4, sleep(1); { u8 r[4] = { 0x20, 2, 0, code }; send_(m->fd, r, 4); } if (code) { free(m->will); m->will = NULL; return -1; } m->in = 1; return 0; }
	case 3: if ((k = field(&p, e, &t)) < 1 || memchr(t, '#', k) || memchr(t, '+', k)) return -1; if (f & 6) { if (e - p < 2) return -1; id = p[0] << 8 | p[1]; p += 2; if ((f & 6) == 4) return -1; { u8 r[4] = { 0x40, 2, id >> 8, id }; send_(m->fd, r, 4); } } publish(t, k, p, e - p, f & 1); return 0;
	case 8: { u8 r[16]; int c = 0; struct text *s, *nw[10]; if (e - p < 2) return -1; r[2] = p[0]; r[3] = p[1]; p += 2;
		while (p < e) { if ((k = field(&p, e, &t)) < 1 || p == e || c == 10) return -1; p++; if ((s = text(t, k, t, 0))) s->next = m->subs, m->subs = s; nw[c] = s; r[4 + c++] = s ? 0 : 0x80; } r[0] = 0x90; r[1] = 2 + c; send_(m->fd, r, 4 + c);
		for (k = 0; k < c; k++) if (nw[k]) for (s = kept; s && m->n >= 0; s = s->next) if (fits(nw[k]->d, nw[k]->tl, s->d, s->tl)) deliver(m, s->d, s->tl, s->d + s->tl, s->n, 1); return 0; }
	case 10: { u8 r[4] = { 0xb0, 2 }; struct text **q, *s; if (e - p < 2) return -1; r[2] = p[0]; r[3] = p[1]; p += 2; while (p < e) { if ((k = field(&p, e, &t)) < 1) return -1; for (q = &m->subs; (s = *q); ) if (s->tl == k && !memcmp(s->d, t, k)) *q = s->next, free(s); else q = &s->next; } send_(m->fd, r, 4); return 0; }
	case 12: d = (u8 *)"\xd0"; { u8 r[2] = { d[0], 0 }; send_(m->fd, r, 2); } return 0; case 14: return -2; case 4: return 0;
	} return -1;
}
static int whole(const u8 *b, int n) { int l = 0, k = 1, s = 0; do { if (k >= n) return 0; if (k > 4) return -1; l |= (b[k] & 127) << s; s += 7; } while (b[k++] & 128); return l + k > LONG ? -1 : l + k; }	/* its length; may be more than there is */
int main(int c, char **v)
{
	int port = 1883, i, n, l, fd; struct pollfd p[MOST]; char who[24];
	for (i = 1; i < c; i++) if (!strcmp(v[i], "-v")) loud = 1; else if (i + 1 < c && !strcmp(v[i], "-p")) port = atoi(v[++i]); else if (i + 1 < c && !strcmp(v[i], "-u")) user = v[++i]; else if (i + 1 < c && !strcmp(v[i], "-P")) pass = v[++i]; else { fputs("usage: mqttd [-p PORT] [-u NAME -P PASSWORD] [-v]\n", stderr); return 2; }
	printf("mqttd: port %d%s\n", port, user ? ", with a password" : ", open to everybody on this network"); fflush(stdout);
	for (;;) {
		for (i = 0; i < MOST; i++) p[i].fd = man[i].fd > 0 ? man[i].fd : -1, p[i].events = POLLIN, p[i].revents = 0; poll(p, MOST, 200);
		for (i = 0; i < MOST; i++) if (man[i].fd > 0) {
			struct man *m = &man[i]; int bye = 0; if (m->n < 0) { leave(m, 0); continue; } if (!p[i].revents) { if (m->alive && millis() - m->last > m->alive) leave(m, 0); continue; }
			m->last = millis(); if ((n = read(m->fd, m->b + m->n, LONG - m->n)) <= 0) { leave(m, 0); continue; }
			for (m->n += n; m->n > 0 && (l = whole(m->b, m->n)) && (l < 0 || l <= m->n); ) { if (l < 0 || (bye = packet(m, m->b, l)) < 0) { bye = bye == -2 ? -2 : -1; break; } if (m->n < 0) { bye = -1; break; } m->n -= l; memmove(m->b, m->b + l, m->n); }
			if (bye || (m->n > 0 && whole(m->b, m->n) < 0)) leave(m, bye == -2);
		}
		for (i = 0; i < MOST && man[i].fd > 0; i++) ; if (i == MOST) { if ((fd = net_accept(port, NULL, 0, 0)) > 0) close(fd); continue; }
		if ((fd = net_accept(port, who, sizeof who, 0)) == -1) { perror("mqttd"); return 1; } if (fd > 0) { if (!(man[i].b = malloc(LONG))) { close(fd); continue; } man[i].fd = fd; man[i].last = millis(); man[i].alive = 10000; }
	}
}
