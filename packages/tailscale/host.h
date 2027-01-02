/* The same on a computer with Linux, as root, for the tests: TAILSCALE_DIR says where the state lies, TAILSCALE_PLAIN=1 that the relay is not encrypted */
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <sys/syscall.h>
#define STATUS "/tmp/.tailscale-host"
#define DIR_ "/tmp/tailscale-host"
static void wall(void *t) { clock_gettime(CLOCK_REALTIME, t); }
static unsigned millis_(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000u + t.tv_nsec / 1000000; }
static void random_(unsigned char *b) { int fd = open("/dev/urandom", O_RDONLY, 0); read(fd, b, 88); close(fd); }
static int clock_set(void) { return 1; }
static int geteuid_(void) { return geteuid(); }
static const char *strpbrk_(const char *s) { return strpbrk(s, " \"\\"); }
static unsigned local_ip(void) { return inet_addr(getenv("TAILSCALE_IP") ? getenv("TAILSCALE_IP") : "10.7.0.1"); }
static void own_name(char *b, int n) { snprintf(b, n, "computer"); }
static void base64(char *o, const unsigned char *d, int n) { static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; int i; for (i = 0; i < n; i += 3) { unsigned v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0); *o++ = T[v >> 18]; *o++ = T[v >> 12 & 63]; *o++ = i + 1 < n ? T[v >> 6 & 63] : '='; *o++ = i + 2 < n ? T[v & 63] : '='; } *o = 0; }
static int connect_(const char *host, int port) { struct sockaddr_in a = { AF_INET, htons(port) }; struct hostent *h = gethostbyname(host); int fd = socket(AF_INET, SOCK_STREAM, 0); if (!h) return -1; memcpy(&a.sin_addr, h->h_addr, 4); if (connect(fd, (void *)&a, sizeof a)) { close(fd); return -1; } return fd; }
static int pipe_to(const char *host, int port, int *in, int *out, int *pid)
{ int a[2], b[2]; char hp[200]; if (getenv("TAILSCALE_PLAIN")) { *pid = 0; *in = connect_(host, port); *out = dup(*in); return *in < 0 ? -1 : 0; } pipe(a); pipe(b); snprintf(hp, sizeof hp, "%s:%d", host, port); if (!(*pid = fork())) { dup2(a[0], 0); dup2(b[1], 1); close(a[1]); close(b[0]); execlp("openssl", "openssl", "s_client", "-quiet", "-verify_quiet", "-servername", host, "-connect", hp, NULL); _exit(1); } close(a[0]); close(b[1]); *out = a[1]; *in = b[0]; return 0; }
static void stop_(int pid) { int s; if (pid > 0) kill(pid, 15), waitpid(pid, &s, 0); }
static int get_(const char *base, const char *what, char *b, int n) { char q[300]; FILE *f; int k; snprintf(q, sizeof q, "curl -s --noproxy '*' '%s%s'", base, what); f = popen(q, "r"); k = fread(b, 1, n - 1, f); b[k] = 0; pclose(f); return k; }
/* the frames of `tun`, made of a real tun device and a UDP socket by a process in between */
static int tun_open(unsigned ip, int port)
{
	int s[2], t = open("/dev/net/tun", O_RDWR), u = socket(AF_INET, SOCK_DGRAM, 0); struct ifreq r; struct sockaddr_in a = { AF_INET, htons(port) }; char q[200]; memset(&r, 0, sizeof r); r.ifr_flags = IFF_TUN | IFF_NO_PI; strcpy(r.ifr_name, "ts0"); if (t < 0 || ioctl(t, TUNSETIFF, &r)) return -1; a.sin_addr.s_addr = getenv("TAILSCALE_IP") ? inet_addr(getenv("TAILSCALE_IP")) : 0; if (bind(u, (void *)&a, sizeof a)) return -1;
	snprintf(q, sizeof q, "ip addr add %u.%u.%u.%u/10 dev ts0; ip link set ts0 mtu 1280 up", ip & 255, ip >> 8 & 255, ip >> 16 & 255, ip >> 24); system(q); socketpair(AF_UNIX, SOCK_STREAM, 0, s);
	if (!fork()) { static unsigned char b[2000], f[2000]; unsigned fn = 0; close(s[0]); for (;;) { struct pollfd p[3] = { { s[1], POLLIN, 0 }, { t, POLLIN, 0 }, { u, POLLIN, 0 } }; int n; poll(p, 3, -1);
		if (p[1].revents && (n = read(t, b + 4, 1500)) > 0) b[0] = n, b[1] = n >> 8, b[2] = b[3] = 0, write(s[1], b, n + 4);
		if (p[2].revents) { struct sockaddr_in w; socklen_t l = sizeof w; if ((n = recvfrom(u, b + 10, 1500, 0, (void *)&w, &l)) > 0 && (!getenv("TAILSCALE_NODIRECT") || w.sin_port == htons(3478))) { memcpy(b + 4, &w.sin_addr, 4); b[8] = ntohs(w.sin_port); b[9] = ntohs(w.sin_port) >> 8; n += 6; b[0] = n; b[1] = n >> 8; b[2] = 1; b[3] = 0; write(s[1], b, n + 4); } }
		if (p[0].revents) { unsigned want = fn < 4 ? 4 : 4 + (f[0] | f[1] << 8); if ((n = read(s[1], f + fn, want - fn)) <= 0) _exit(0); fn += n; if (fn >= 4 && fn == 4u + (f[0] | f[1] << 8)) { if (!f[2]) write(t, f + 4, fn - 4); else { struct sockaddr_in w = { AF_INET }; memcpy(&w.sin_addr, f + 4, 4); w.sin_port = htons(f[8] | f[9] << 8); sendto(u, f + 10, fn - 10, 0, (void *)&w, sizeof w); } fn = 0; } } } }
	close(s[1]); close(t); close(u); return s[0];
}
static void tun_write(int fd, const unsigned char *b, int n) { write(fd, b, n); }
static int service_up(void) { return 1; } static void service_down(void) { }
static void cert_(void) { }
