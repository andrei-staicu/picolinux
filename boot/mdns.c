/*
 * The name on the network: NAME.local (multicast DNS, RFC 6762) and the SSH service. In place of lwIP's responder, which
 * never says "there is no IPv6 address": Macs then wait five seconds for one, at every connection.
 */
#include <string.h>
#include "lwip/udp.h"
#include "lwip/igmp.h"
#include "net.h"

static struct udp_pcb *pcb;
static struct netif *on;
static const char *name;
static const ip_addr_t group = IPADDR4_INIT_BYTES(224, 0, 0, 251);

#define A	1
#define PTR	12
#define TXT	16
#define AAAA	28
#define SRV	33
#define NSEC	47
#define ANY	255
#define UNIQUE	0x8001		/* class IN, and nobody else has this record */

struct out { uint8_t *p; int n; };
static void byte(struct out *o, int x) { o->p[o->n++] = x; }
static void half(struct out *o, int x) { byte(o, x >> 8); byte(o, x); }
static void label(struct out *o, const char *s) { int l = strlen(s); byte(o, l); memcpy(o->p + o->n, s, l); o->n += l; }
static void host_name(struct out *o) { label(o, name); label(o, "local"); byte(o, 0); }
static void ssh_name(struct out *o) { label(o, "_ssh"); label(o, "_tcp"); label(o, "local"); byte(o, 0); }
static void head(struct out *o, int type, int class, int ttl) { half(o, type); half(o, class); half(o, 0); half(o, ttl); }

/* Everything there is to say fits into one packet of about 200 bytes, so there is only one answer. */
static void answer(const ip_addr_t *to, u16_t port, int id, const uint8_t *q, int qn, int ttl)
{
	struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, 300 + qn, PBUF_RAM);
	struct out o; int at, unique = qn ? 1 : UNIQUE;	/* only for those who speak multicast DNS themselves */

	if (!p) return;
	o.p = p->payload; o.n = 0;
	half(&o, id); half(&o, 0x8400); half(&o, qn ? 1 : 0); half(&o, 5); half(&o, 0); half(&o, 0);
	if (qn) { memcpy(o.p + o.n, q, qn); o.n += qn; }	/* ordinary resolvers want their question back */
	host_name(&o); head(&o, A, unique, ttl); half(&o, 4); memcpy(o.p + o.n, netif_ip4_addr(on), 4); o.n += 4;
	host_name(&o); head(&o, NSEC, unique, ttl); half(&o, strlen(name) + 8 + 3); host_name(&o); byte(&o, 0); byte(&o, 1); byte(&o, 0x40);	/* only A */
	ssh_name(&o); head(&o, PTR, 1, ttl); at = o.n; half(&o, 0); label(&o, name); ssh_name(&o); o.p[at + 1] = o.n - at - 2;
	label(&o, name); ssh_name(&o); head(&o, SRV, unique, ttl); half(&o, 6 + strlen(name) + 8); half(&o, 0); half(&o, 0); half(&o, 22); host_name(&o);
	label(&o, name); ssh_name(&o); head(&o, TXT, unique, ttl); half(&o, 1); byte(&o, 0);
	pbuf_realloc(p, o.n);
	udp_sendto_if(pcb, p, to, port, on);
	pbuf_free(p);
}

/* Reads a name into s with dots, in small letters. Returns the place after it, or -1. */
static int read_name(struct pbuf *p, int at, char *s, int max)
{
	int n = 0, end = -1, hops = 0;

	for (;;) {
		int l = pbuf_try_get_at(p, at);
		if (l < 0) return -1;
		if ((l & 0xc0) == 0xc0) {
			int l2 = pbuf_try_get_at(p, at + 1);
			if (l2 < 0 || ++hops > 8) return -1;
			if (end < 0) end = at + 2;
			at = (l & 63) << 8 | l2;
			continue;
		}
		at++;
		if (!l) break;
		if (l > 63) return -1;
		while (l--) { int c = pbuf_try_get_at(p, at++); if (c < 0) return -1; if (c >= 'A' && c <= 'Z') c |= 32; if (n < max - 2) s[n++] = c; }
		if (n < max - 2) s[n++] = '.';
	}
	s[n] = 0;
	return end < 0 ? at : end;
}
static bool is(const char *s, const char *end)	/* NAME followed by end */
{
	const char *h = name;
	while (*h) { int c = *h++; if (c >= 'A' && c <= 'Z') c |= 32; if (*s++ != c) return false; }
	return !strcmp(s, end);
}

static void heard_(void *x, struct udp_pcb *u, struct pbuf *p, const ip_addr_t *from, u16_t port)
{
	uint8_t h[12]; char s[80]; int at = 12, i, first = 0; bool mine = false, direct = false;

	if (on && pbuf_copy_partial(p, h, 12, 0) == 12 && !(h[2] & 0x80))	/* a question */
		for (i = h[4] << 8 | h[5]; i > 0 && !mine; i--) {
			int type, class, start = at;
			if ((at = read_name(p, at, s, sizeof s)) < 0 || at + 4 > p->tot_len) break;
			type = pbuf_get_at(p, at) << 8 | pbuf_get_at(p, at + 1); class = pbuf_get_at(p, at + 2) << 8; at += 4;
			if (is(s, ".local.")) mine = type == A || type == AAAA || type == ANY;
			else if (is(s, "._ssh._tcp.local.")) mine = type == SRV || type == TXT || type == ANY;
			else if (!strcmp(s, "_ssh._tcp.local.")) mine = type == PTR || type == ANY;
			direct = class & 0x8000; first = start;
		}
	if (mine && port != 5353) {
		uint8_t q[90]; int n = MIN(at - first, (int)sizeof q);
		pbuf_copy_partial(p, q, n, first);
		answer(from, port, h[0] << 8 | h[1], q, n, 10);
	} else if (mine) answer(direct ? from : &group, 5353, 0, NULL, 0, 120);
	pbuf_free(p);
}

void mdns_off(void)
{
	if (!on) return;
	answer(&group, 5353, 0, NULL, 0, 0);		/* good bye */
	igmp_leavegroup_netif(on, ip_2_ip4(&group));
	udp_remove(pcb); pcb = NULL; on = NULL;
}
void mdns_on(struct netif *n, const char *host)
{
	mdns_off();
	name = host;
	if (!(pcb = udp_new())) return;
	pcb->ttl = 255; pcb->mcast_ttl = 255; ip_set_option(pcb, SOF_REUSEADDR);
	if (udp_bind(pcb, IP_ANY_TYPE, 5353)) { udp_remove(pcb); pcb = NULL; return; }
	udp_recv(pcb, heard_, NULL); on = n;
	igmp_joingroup_netif(n, ip_2_ip4(&group));
	answer(&group, 5353, 0, NULL, 0, 120);
}
