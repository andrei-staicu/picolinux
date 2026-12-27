#pragma once
/* Calls to and from other computers over TCP. What comes back is a file descriptor for read, write, poll and close; read gives 0 when the
 * other side has finished. At most five callers at a time, besides people on SSH. */
#ifdef __cplusplus
extern "C" {
#endif
int net_connect(const char *host, int port);			/* -1: no such computer, or it refuses */
/* Waits so many milliseconds for somebody who calls this port, -1 for ever, 0 not at all. who gets "ADDRESS PORT". -1: error, -2: nobody yet.
 * The port stays open as long as this is called at least every 5 seconds. Ports below 1024 are for root. */
int net_accept(int port, char *who, int room, int ms);
#ifdef __cplusplus
}
#endif
