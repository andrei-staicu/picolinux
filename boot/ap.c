/*
 * A network of the board's own: what a phone needs from it. Addresses (DHCP) for six guests, and a name server that knows
 * one answer: every name is this board. So a phone finds out by itself that there is a page to look at.
 * Both answers are made in the packet of the question; there is no memory to spare on this side.
 */
#include <string.h>
#include "lwip/udp.h"
#include "lwip/netif.h"
#include "net.h"
#define GUESTS 6
#define FIRST 10			/* they get .10 to .15 */
static uint32_t guest[GUESTS];		/* a hash of the hardware address: who comes back gets the same place */
static struct udp_pcb *dhcp, *dns;
static uint8_t oldest;
static uint8_t *put(uint8_t *o, int code, const void *p, int n) { *o++ = code; *o++ = n; memcpy(o, p, n); return o + n; }
static void on_dhcp(void *arg, struct udp_pcb *u, struct pbuf *p, const ip_addr_t *from, u16_t port)
{
	struct netif *n = arg; uint8_t *b = p->payload, *o, *e = b + p->len, type = 0; uint32_t h = 5381, me = netif_ip4_addr(n)->addr, ip, want = 0; int i;
	static const uint8_t day[4] = { 0, 1, 0x51, 0x80 };
	if (p->len < 280 || p->len != p->tot_len || b[0] != 1 || b[2] != 6 || memcmp(b + 236, "\x63\x82\x53\x63", 4)) goto out;
	for (o = b + 240; o + 1 < e && *o != 255; ) {
		if (!*o) { o++; continue; }
		if (o + 2 + o[1] > e) break;
		if (*o == 53 && o[1] == 1) type = o[2]; else if (*o == 50 && o[1] == 4) memcpy(&want, o + 2, 4); else if (*o == 54 && o[1] == 4 && memcmp(o + 2, &me, 4)) goto out;	/* meant for another server */
		o += 2 + o[1];
	}
	if (type != 1 && type != 3) goto out;
	for (i = 0; i < 6; i++) h = h * 33 + b[28 + i];
	for (i = 0; i < GUESTS && guest[i] != h; i++) ;
	if (i == GUESTS) for (i = 0; i < GUESTS && guest[i]; i++) ;
	if (i == GUESTS) i = oldest++ % GUESTS;
	guest[i] = h; ip = (me & PP_HTONL(0xffffff00)) | PP_HTONL(FIRST + i); if (!want) memcpy(&want, b + 12, 4);
	type = type == 1 ? 2 : want && want != ip ? 6 : 5;	/* offer; no, that was in another network; yes */
	b[0] = 2; memset(b + 12, 0, 16); if (type != 6) memcpy(b + 16, &ip, 4); memcpy(b + 20, &me, 4); memset(b + 44, 0, 192);
	o = put(put(b + 240, 53, &type, 1), 54, &me, 4);
	if (type != 6) o = put(put(put(put(o, 51, day, 4), 1, &netif_ip4_netmask(n)->addr, 4), 3, &me, 4), 6, &me, 4);
	*o++ = 255; memset(o, 0, e - o); udp_sendto_if(u, p, IP_ADDR_BROADCAST, 68, n);
out:	pbuf_free(p);
}
static void on_dns(void *arg, struct udp_pcb *u, struct pbuf *p, const ip_addr_t *from, u16_t port)
{
	struct netif *n = arg; uint8_t *b = p->payload, *q = b + 12, *e = b + p->len; struct pbuf *a; int l, is_a;
	if (p->len != p->tot_len || p->len < 17 || b[2] & 0x80 || b[4] || b[5] != 1) goto out;
	while (q < e && *q && *q < 64) q += *q + 1;
	if (q + 5 > e || *q) goto out;
	is_a = !q[1] && q[2] == 1; l = q + 5 - b; if (!(a = pbuf_alloc(PBUF_TRANSPORT, l + (is_a ? 16 : 0), PBUF_RAM))) goto out;
	b[2] = 0x85; b[3] = 0x80; memset(b + 6, 0, 6); b[7] = is_a; memcpy(a->payload, b, l);
	if (is_a) memcpy((uint8_t *)a->payload + l, "\xc0\x0c\0\1\0\1\0\0\0\x1e\0\4", 12), memcpy((uint8_t *)a->payload + l + 12, &netif_ip4_addr(n)->addr, 4);
	udp_sendto_if(u, a, from, port, n); pbuf_free(a);
out:	pbuf_free(p);
}
void ap_serve(struct netif *n)
{
	ap_stop();
	if ((dhcp = udp_new())) { ip_set_option(dhcp, SOF_BROADCAST); udp_bind(dhcp, IP_ANY_TYPE, 67); udp_recv(dhcp, on_dhcp, n); }
	if ((dns = udp_new())) { udp_bind(dns, IP_ANY_TYPE, 53); udp_recv(dns, on_dns, n); }
}
void ap_stop(void) { if (dhcp) udp_remove(dhcp); if (dns) udp_remove(dns); dhcp = dns = NULL; }
