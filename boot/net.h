#ifndef PL_NET_H
#define PL_NET_H
void net_poll(void);
int net_request(const char *req, char *reply, unsigned max);
void net_bell(void);
#endif
