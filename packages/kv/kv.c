/* kv: a small store of names and values for the network, which understands the protocol of Redis (RESP 2), so its tools and libraries work:
 *   kv [-p PORT] [-a PASSWORD] [-m KILOBYTES] [FILE]          redis-cli -h pico.local set lamp on
 * PING ECHO AUTH SELECT QUIT GET SET (EX PX NX XX) SETEX MSET MGET GETSET DEL EXISTS INCR DECR INCRBY DECRBY APPEND STRLEN KEYS DBSIZE TYPE EXPIRE TTL PERSIST FLUSHALL SAVE INFO
 * With a FILE, everything is written there three seconds after the last change, first beside it, so a power cut leaves the old or the new one. */
#include <net.h>
#include <pico.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <time.h>
#define MOST 5
#define LONG 4096			/* the longest request */
#define WORDS 24
struct item { struct item *next; unsigned until; short kl; int vl; char d[]; };	/* until: second of its end, 0 for never */
static struct item *table[64]; static int items, bytes, limit = 60 * 1024, dirty; static unsigned changed;
static struct man { int fd, n, in; char *b; } man[MOST]; static const char *pass, *file; static struct man *to; static char out[512]; static int on;
static unsigned now(void) { return time(NULL); }
static void flush_(void) { int k = 0, r; while (k < on && (r = write(to->fd, out + k, on - k)) > 0) k += r; on = 0; }
static void put(const char *d, int n) { while (n) { int k = (int)sizeof out - on; if (k > n) k = n; memcpy(out + on, d, k); on += k; d += k; n -= k; if (on == sizeof out) flush_(); } }
static void say(const char *s) { put(s, strlen(s)); put("\r\n", 2); }
static void number(char k, int v) { char t[16]; put(t, snprintf(t, sizeof t, "%c%d\r\n", k, v)); }
static void bulk(const char *d, int n) { if (n < 0) { say("$-1"); return; } number('$', n); put(d, n); put("\r\n", 2); }
static unsigned hash(const char *k, int n) { unsigned h = 5381; while (n--) h = h * 33 ^ (unsigned char)*k++; return (h ^ h >> 8) % 64; }
static struct item **find(const char *k, int n)
{
	struct item **p = &table[hash(k, n)];
	while (*p) { struct item *i = *p; if (i->until && now() >= i->until) { *p = i->next; items--; bytes -= sizeof *i + i->kl + i->vl; free(i); continue; } if (i->kl == n && !memcmp(i->d, k, n)) return p; p = &i->next; } return p;
}
static void touch(void) { dirty = 1; changed = now(); }
static int drop(const char *k, int n) { struct item **p = find(k, n), *i = *p; if (!i) return 0; *p = i->next; items--; bytes -= sizeof *i + i->kl + i->vl; free(i); touch(); return 1; }
static struct item *store(const char *k, int kl, const char *a, int al, const char *b, int bl, unsigned until)	/* the value is a and b together */
{
	struct item *i, **p; int size = sizeof *i + kl + al + bl; struct item *old = *find(k, kl); int was = old ? (int)sizeof *old + old->kl + old->vl : 0;
	if (bytes - was + size > limit || !(i = malloc(size))) return NULL; i->kl = kl; i->vl = al + bl; i->until = until; memcpy(i->d, k, kl); memcpy(i->d + kl, a, al); memcpy(i->d + kl + al, b, bl);
	drop(k, kl); p = &table[hash(k, kl)]; i->next = *p; *p = i; items++; bytes += size; touch(); return i;
}
static int like(const char *p, const char *pe, const char *s, const char *e)	/* * ? [abc] */
{
	for (; p < pe; p++, s++) {
		if (*p == '*') { for (p++; s <= e; s++) if (like(p, pe, s, e)) return 1; return 0; } if (s == e) return 0;
		if (*p == '[') { int hit = 0, no = p[1] == '^'; for (p += 1 + no; p < pe && *p != ']'; p++) if (p + 2 < pe && p[1] == '-') { hit |= *s >= *p && *s <= p[2]; p += 2; } else hit |= *p == *s; if (hit == no) return 0; } else if (*p != '?' && *p != *s) return 0;
	} return s == e;
}
static void save(void)
{
	char t[120]; FILE *f; int i; struct item *k; if (!file) return; snprintf(t, sizeof t, "%s.new", file); if (!(f = fopen(t, "w"))) { perror(t); return; }
	for (i = 0; i < 64; i++) for (k = table[i]; k; k = k->next) { fprintf(f, "%d %d %u\n", k->kl, k->vl, k->until); fwrite(k->d, 1, k->kl + k->vl, f); fputc('\n', f); }
	if (fclose(f) || rename(t, file)) perror(file); dirty = 0;
}
static void load(void)
{
	FILE *f = file ? fopen(file, "r") : NULL; int a, b; unsigned u; char l[40], *d; if (!f) return;
	while (fgets(l, sizeof l, f) && sscanf(l, "%d %d %u", &a, &b, &u) == 3 && a >= 0 && b >= 0 && a + b < 65536 && (d = malloc(a + b + 1))) { if (fread(d, 1, a + b + 1, f) == (size_t)(a + b + 1) && !(u && u <= now())) store(d, a, d + a, b, "", 0, u); free(d); } fclose(f); dirty = 0;
}
static const char *const names[] = { "PING", "ECHO", "AUTH", "SELECT", "QUIT", "GET", "SET", "SETEX", "MSET", "MGET", "GETSET", "DEL", "EXISTS", "INCR", "DECR", "INCRBY", "DECRBY", "APPEND", "STRLEN", "KEYS", "DBSIZE", "TYPE", "EXPIRE", "TTL", "PERSIST", "FLUSHALL", "FLUSHDB", "SAVE", "INFO", "COMMAND", "CONFIG", "CLIENT", NULL };
static const signed char least[] = { 1, 2, 2, 2, 1, 2, 3, 4, 3, 2, 3, 2, 2, 2, 2, 3, 3, 3, 2, 2, 1, 2, 3, 2, 2, 1, 1, 1, 1, 1, 1, 1 };
enum { PING, ECHO_, AUTH, SELECT, QUIT, GET, SET, SETEX, MSET, MGET, GETSET, DEL, EXISTS, INCR, DECR, INCRBY, DECRBY, APPEND, STRLEN, KEYS, DBSIZE, TYPE, EXPIRE, TTL, PERSIST, FLUSHALL, FLUSHDB, SAVE, INFO, COMMAND, CONFIG, CLIENT };
static int whole(const char *s, int n, int *v) { char t[14], *e; long x; if (!n || n > 12) return 0; memcpy(t, s, n); t[n] = 0; x = strtol(t, &e, 10); *v = x; return !*e; }
static void obey(struct man *m, char **a, int *l, int c)
{
	int k, i, v, d; struct item *it; if (!c) return; for (k = 0; names[k] && (strlen(names[k]) != (size_t)l[0] || strncasecmp(names[k], a[0], l[0])); k++) ;
	if (!names[k]) { say("-ERR unknown command"); return; } if (c < least[k]) { say("-ERR wrong number of arguments"); return; } if (!m->in && k != AUTH && k != QUIT) { say("-NOAUTH Authentication required."); return; }
	it = c > 1 && k >= GET && k <= PERSIST && k != KEYS ? *find(a[1], l[1]) : NULL;
	switch (k) {
	case PING: if (c > 1) bulk(a[1], l[1]); else say("+PONG"); return; case ECHO_: bulk(a[1], l[1]); return;
	case AUTH: if (!pass) { say("-ERR no password is set"); return; } m->in = strlen(pass) == (size_t)l[c - 1] && !memcmp(pass, a[c - 1], l[c - 1]); if (!m->in) sleep(1); say(m->in ? "+OK" : "-WRONGPASS invalid password"); return;
	case SELECT: say(l[1] == 1 && a[1][0] == '0' ? "+OK" : "-ERR there is only database 0"); return; case QUIT: say("+OK"); m->n = -1; return;
	case GET: if (it) bulk(it->d + it->kl, it->vl); else bulk("", -1); return; case STRLEN: number(':', it ? it->vl : 0); return; case TYPE: say(it ? "+string" : "+none"); return;
	case SET: { unsigned until = 0; int nx = 0, xx = 0; for (i = 3; i < c; i++) { if (l[i] != 2) break; if (!strncasecmp(a[i], "NX", 2)) nx = 1; else if (!strncasecmp(a[i], "XX", 2)) xx = 1; else if (i + 1 < c && (!strncasecmp(a[i], "EX", 2) || !strncasecmp(a[i], "PX", 2)) && whole(a[i + 1], l[i + 1], &v) && v > 0) { until = now() + ((a[i][0] | 32) == 'p' ? (v + 999) / 1000 : v); i++; } else break; }
		if (i < c) { say("-ERR syntax error"); return; } if ((nx && it) || (xx && !it)) { bulk("", -1); return; } say(store(a[1], l[1], a[2], l[2], "", 0, until) ? "+OK" : "-OOM the store is full"); return; }
	case SETEX: if (!whole(a[2], l[2], &v) || v <= 0) { say("-ERR invalid expire time"); return; } say(store(a[1], l[1], a[3], l[3], "", 0, now() + v) ? "+OK" : "-OOM the store is full"); return;
	case MSET: if (!(c & 1)) { say("-ERR wrong number of arguments"); return; } for (i = 1; i < c; i += 2) if (!store(a[i], l[i], a[i + 1], l[i + 1], "", 0, 0)) { say("-OOM the store is full"); return; } say("+OK"); return;
	case MGET: number('*', c - 1); for (i = 1; i < c; i++) if ((it = *find(a[i], l[i]))) bulk(it->d + it->kl, it->vl); else bulk("", -1); return;
	case GETSET: if (it) bulk(it->d + it->kl, it->vl); else bulk("", -1); store(a[1], l[1], a[2], l[2], "", 0, 0); return;
	case DEL: for (i = 1, v = 0; i < c; i++) v += drop(a[i], l[i]); number(':', v); return; case EXISTS: for (i = 1, v = 0; i < c; i++) v += !!*find(a[i], l[i]); number(':', v); return;
	case INCR: case DECR: case INCRBY: case DECRBY: { char t[14]; d = 1; v = 0; if ((k == INCRBY || k == DECRBY) && !whole(a[2], l[2], &d)) { say("-ERR value is not an integer"); return; } if (it && !whole(it->d + it->kl, it->vl, &v)) { say("-ERR value is not an integer"); return; }
		if (k == DECR || k == DECRBY) d = -d; v = (unsigned)v + d; if (!store(a[1], l[1], t, snprintf(t, sizeof t, "%d", v), "", 0, it ? it->until : 0)) { say("-OOM the store is full"); return; } number(':', v); return; }
	case APPEND: { struct item *x = it ? store(a[1], l[1], it->d + it->kl, it->vl, a[2], l[2], it->until) : store(a[1], l[1], a[2], l[2], "", 0, 0); if (x) number(':', x->vl); else say("-OOM the store is full"); return; }
	case KEYS: for (d = 0; d < 2; d++) { for (i = v = 0; i < 64; i++) for (it = table[i]; it; it = it->next) if (!(it->until && now() >= it->until) && like(a[1], a[1] + l[1], it->d, it->d + it->kl)) { v++; if (d) bulk(it->d, it->kl); } if (!d) number('*', v); } return;
	case DBSIZE: number(':', items); return; case EXPIRE: if (!whole(a[2], l[2], &v)) { say("-ERR value is not an integer"); return; } if (it) { if (v <= 0) drop(a[1], l[1]); else it->until = now() + v, touch(); } number(':', !!it); return;
	case TTL: number(':', !it ? -2 : it->until ? (int)(it->until - now()) : -1); return; case PERSIST: v = it && it->until; if (v) it->until = 0, touch(); number(':', v); return;
	case FLUSHALL: case FLUSHDB: for (i = 0; i < 64; i++) while ((it = table[i])) table[i] = it->next, free(it); items = bytes = 0; touch(); say("+OK"); return; case SAVE: save(); say("+OK"); return;
	case INFO: { char t[200]; bulk(t, snprintf(t, sizeof t, "# Server\r\nredis_version:0.0.0-kv\r\nuptime_in_seconds:%u\r\n# Memory\r\nused_memory:%d\r\nmaxmemory:%d\r\n# Keyspace\r\ndb0:keys=%d\r\n", millis() / 1000, bytes, limit, items)); return; }
	case CONFIG: case COMMAND: say("*0"); return; case CLIENT: say("+OK"); return;
	}
}
static int request(struct man *m)	/* the first one in the buffer: its length, 0 while it is incomplete, -1 when it is nonsense */
{
	char *a[WORDS], *p = m->b, *e = m->b + m->n, *q; int l[WORDS], c, i, n; if (p == e) return 0;
	#define LINE(x) if (!(x = memchr(p, '\n', e - p))) return e - p > LONG - 10 ? -1 : 0
	if (*p != '*') { LINE(q); for (c = 0; p < q && c < WORDS; ) { while (p < q && (*p == ' ' || *p == '\r')) p++; if (p == q) break; a[c] = p; while (p < q && *p != ' ' && *p != '\r') p++; l[c] = p - a[c]; c++; } obey(m, a, l, c); return m->n < 0 ? -1 : q + 1 - m->b; }
	LINE(q); c = atoi(p + 1); if (c < 0 || c > WORDS) return -1; p = q + 1;
	for (i = 0; i < c; i++) { LINE(q); if (*p != '$') return -1; n = atoi(p + 1); if (n < 0 || n > LONG) return -1; p = q + 1; if (e - p < n + 2) return 0; a[i] = p; l[i] = n; p += n + 2; }
	obey(m, a, l, c); return m->n < 0 ? -1 : p - m->b;
}
int main(int c, char **v)
{
	int port = 6379, i, fd, n; struct pollfd p[MOST]; char who[24];
	for (i = 1; i < c; i++) if (!strcmp(v[i], "-p") && i + 1 < c) port = atoi(v[++i]); else if (!strcmp(v[i], "-a") && i + 1 < c) pass = v[++i]; else if (!strcmp(v[i], "-m") && i + 1 < c) limit = atoi(v[++i]) * 1024; else if (v[i][0] == '-') { fputs("usage: kv [-p PORT] [-a PASSWORD] [-m KILOBYTES] [FILE]\n", stderr); return 2; } else file = v[i];
	load(); printf("kv: %d names; redis-cli -h pico.local -p %d\n", items, port); fflush(stdout);
	for (;;) {
		for (i = 0; i < MOST; i++) p[i].fd = man[i].fd > 0 ? man[i].fd : -1, p[i].events = POLLIN, p[i].revents = 0;
		poll(p, MOST, 200); if (dirty && now() - changed >= 3) save();
		for (i = 0; i < MOST; i++) if (man[i].fd > 0 && p[i].revents) {
			struct man *m = &man[i]; to = m; n = read(m->fd, m->b + m->n, LONG + 200 - m->n); if (n <= 0) m->n = -1; else for (m->n += n; m->n > 0; ) { n = request(m); if (n < 0) { if (m->n >= 0) say("-ERR Protocol error"); m->n = -1; } if (n <= 0) break; m->n -= n; memmove(m->b, m->b + n, m->n); }
			flush_(); if (m->n < 0) close(m->fd), free(m->b), memset(m, 0, sizeof *m);
		}
		for (i = 0; i < MOST && man[i].fd > 0; i++) ; if (i == MOST) { if ((fd = net_accept(port, NULL, 0, 0)) > 0) close(fd); continue; }
		if ((fd = net_accept(port, who, sizeof who, 0)) == -1) { perror("kv"); return 1; } if (fd > 0) { if (!(man[i].b = malloc(LONG + 200))) { close(fd); continue; } man[i].fd = fd; man[i].n = 0; man[i].in = !pass; }
	}
}
