#ifndef PL_NET_H
#define PL_NET_H
void net_poll(void);
void net_hangup(const char *why);	/* ends the SSH sessions */
int net_request(const char *req, char *reply, unsigned max);
void net_bell(void);
#endif
