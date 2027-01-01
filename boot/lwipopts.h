/* lwIP sized for eight connections, which get less room each when they are many, DHCP, DNS, NTP and mDNS in ~14 KB. */
#ifndef LWIPOPTS_H
#define LWIPOPTS_H
#define NO_SYS 1
#define SYS_LIGHTWEIGHT_PROT 0
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define MEM_ALIGNMENT 4
#define MEM_SIZE 9380
#define MEMP_NUM_PBUF 8
#define MEMP_NUM_UDP_PCB 6	/* DHCP, DNS, NTP, mDNS, one for programs and that of `tun` */
#define MEMP_NUM_TCP_PCB 12
#define MEMP_NUM_TCP_PCB_LISTEN 5	/* SSH, the page, and three servers of the user's */
#define MEMP_NUM_TCP_SEG 48
#define MEMP_NUM_REASSDATA 1
#define MEMP_NUM_ARP_QUEUE 2
#define PBUF_POOL_SIZE 12
#define TCP_MSS 536
#define PBUF_POOL_BUFSIZE 608
#define TCP_WND (4 * TCP_MSS)
#define TCP_SND_BUF (4 * TCP_MSS)
#define TCP_SND_QUEUELEN 12
#define TCP_QUEUE_OOSEQ 0
#define TCP_LISTEN_BACKLOG 1	/* too many web requests at once: the browser asks again a second later */
#define LWIP_TCP_KEEPALIVE 1
#define SO_REUSE 1	/* a server that starts again takes its port back at once */
#define LWIP_ARP 1
#define ARP_TABLE_SIZE 5
#define IP_REASSEMBLY 0
#define IP_FRAG 0
#define LWIP_ICMP 1
#define LWIP_RAW 0
#define LWIP_DHCP 1
#define LWIP_DNS 1
#define DNS_TABLE_SIZE 2
#define DNS_MAX_NAME_LENGTH 64
#define LWIP_IGMP 1
#define LWIP_NUM_NETIF_CLIENT_DATA 1
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_NETIF_STATUS_CALLBACK 0
#define LWIP_NETIF_EXT_STATUS_CALLBACK 1
#define LWIP_NETIF_LINK_CALLBACK 0
#define LWIP_NETIF_TX_SINGLE_PBUF 1
#define DHCP_DOES_ARP_CHECK 0
#define LWIP_DHCP_DOES_ACD_CHECK 0
#define LWIP_STATS 0
#define LWIP_SO_RCVBUF 0
#define MEMP_NUM_SYS_TIMEOUT (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 10)
#define LWIP_CHKSUM_ALGORITHM 3
#define SNTP_SERVER_DNS 1
#define SNTP_STARTUP_DELAY 0
#define SNTP_UPDATE_DELAY 3600000
void net_set_time(unsigned int sec);
#define SNTP_SET_SYSTEM_TIME(sec) net_set_time(sec)
struct pbuf; struct netif;
int net_ip4_input(struct pbuf *p, struct netif *n);
#define LWIP_HOOK_IP4_INPUT(p, n) net_ip4_input(p, n)
struct netif *net_route(const void *to);
#define LWIP_HOOK_IP4_ROUTE_SRC(src, dest) net_route(dest)
#define LWIP_RAND() ((u32_t)get_rand_32())
#include "pico/rand.h"
#endif
