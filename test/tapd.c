/* TAP interface <-> stdin/stdout, frames prefixed with a 16-bit length */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/if_tun.h>
static int all(int fd, unsigned char *b, int n) { int r; while (n) { if ((r = read(fd, b, n)) <= 0) return -1; b += r; n -= r; } return 0; }
int main(void)
{
	struct ifreq r = { .ifr_flags = IFF_TAP | IFF_NO_PI }; unsigned char b[2000]; int t = open("/dev/net/tun", O_RDWR), n;
	strcpy(r.ifr_name, "pico0"); if (ioctl(t, TUNSETIFF, &r)) { perror("tap"); return 1; }
	for (;;) {
		struct pollfd p[2] = { { t, POLLIN }, { 0, POLLIN } }; poll(p, 2, -1);
		if (p[0].revents) { n = read(t, b + 2, 1600); if (n > 0 && n <= 1520) { b[0] = n; b[1] = n >> 8; if (write(1, b, n + 2) < 0) return 0; } }
		if (p[1].revents) { if (all(0, b, 2)) return 0; n = b[0] | b[1] << 8; if (all(0, b, n)) return 0; if (write(t, b, n) < 0) perror("tx"); }
	}
}
