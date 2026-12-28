#ifndef PL_NET_H
#define PL_NET_H
/* The SDK's MIN reads its arguments twice. The other core may move a ring counter in between,
 * and the result is then larger than both limits. A function reads each one once. */
#undef MIN
static inline uint32_t MIN(uint32_t a, uint32_t b) { return a < b ? a : b; }

void net_poll(void);
bool flash_turn(void);			/* main.c: writes to the flash if Linux waits for that */
struct netif;
void ap_serve(struct netif *n);		/* ap.c: addresses and names for the guests of our own network */
void ap_stop(void);
void mdns_on(struct netif *n, const char *host);	/* mdns.c: NAME.local */
void mdns_off(void);
void net_hangup(const char *why);	/* ends the SSH sessions */
int net_request(const char *req, char *reply, unsigned max);
void net_bell(void);
void net_off(void);			/* the radio chip loses its power */
#endif
