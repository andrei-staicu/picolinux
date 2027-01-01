/* What this program needs from PicoLinux */
#define DIR_ "/etc/tailscale"
#define STATUS "/tmp/.tailscale"
__attribute__((naked, noinline, returns_twice)) static int vfork_(void) { __asm__("mov ip, r7\n movs r7, #190\n svc 0\n mov r7, ip\n bx lr\n"); }
#define SIGPIPE 13
static void wall(void *t) { syscall(403, 0, (long)t, 0, 0, 0, 0); }	/* s64 seconds, s64 nanoseconds */
static unsigned millis_(void) { return millis(); }
static void random_(unsigned char *b) { char h[72]; int i, fd = open("/dev/urandom", O_RDONLY, 0); read(fd, b, 64); close(fd); if (pico("random", h, 65) > 31) for (i = 0; i < 24; i++) b[64 + i] = h[i]; }
static int clock_set(void) { return time(NULL) > 1700000000; }
static int geteuid_(void) { return syscall(201, 0, 0, 0, 0, 0, 0); }
static const char *strpbrk_(const char *s) { for (; *s; s++) if (*s <= ' ' || *s == '"' || *s == '\\' || *s > 126) return s; return NULL; }
static unsigned local_ip(void) { static unsigned v, at; char b[300], *p; unsigned a = 0; int i; if (v && millis() - at < 20000) return v; if (pico("ifcfg", b, 300) < 0 || strncmp(b, "up ", 3)) return 0; for (p = b + 3, i = 0; i < 4; i++) { a |= strtoul(p, &p, 10) << 8 * i; p++; } at = millis(); return v = a; }
static void own_name(char *b, int n) { int fd = open("/etc/hostname", O_RDONLY, 0); int k = fd < 0 ? -1 : read(fd, b, n - 1); if (fd >= 0) close(fd); b[k > 0 ? k : 0] = 0; b[strcspn(b, "\n \"\\")] = 0; if (!b[0]) strcpy(b, "pico"); }
static void base64(char *o, const unsigned char *d, int n) { static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; int i; for (i = 0; i < n; i += 3) { unsigned v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0); *o++ = T[v >> 18]; *o++ = T[v >> 12 & 63]; *o++ = i + 1 < n ? T[v >> 6 & 63] : '='; *o++ = i + 2 < n ? T[v & 63] : '='; } *o = 0; }
static int connect_(const char *host, int port) { return net_connect(host, port); }
static char *env_[4] = { "PATH=/usr/local/bin:/bin", "HOME=/root" };	/* and SSL_CERT_FILE, when there is one */
static int spawn(char **a, int in, int out, int shut1, int shut2) { int pid = vfork_(); if (!pid) { if (in >= 0) syscall(63, in, 0, 0, 0, 0, 0); syscall(63, out, 1, 0, 0, 0, 0); if (in > 2) close(in); close(out); close(shut1); if (shut2 >= 0) close(shut2); syscall(11, (long)"/bin/sh", (long)a, (long)env_, 0, 0, 0); syscall(1, 127, 0, 0, 0, 0, 0); } return pid; }
static int pipe_to(const char *host, int port, int *in, int *out, int *pid)	/* encrypted */
{ int a[2], b[2]; static char q[120]; char *v[] = { "sh", "-c", q, NULL }; snprintf(q, sizeof q, "exec nc -c %s %d", host, port); if (syscall(359, (long)a, 0, 0, 0, 0, 0) < 0) return -1; if (syscall(359, (long)b, 0, 0, 0, 0, 0) < 0) { close(a[0]); close(a[1]); return -1; } *pid = spawn(v, a[0], b[1], a[1], b[0]); close(a[0]); close(b[1]); *out = a[1]; *in = b[0]; return *pid < 0 ? -1 : 0; }
static void stop_(int pid) { int s; if (pid > 0) kill(pid, 15), syscall(114, pid, (long)&s, 0, 0, 0, 0); }
static int get_(const char *base, const char *what, char *b, int n)	/* a page, over https */
{ static char q[260]; int p[2], k, at = 0, pid, s; char *v[] = { "sh", "-c", q, NULL }; snprintf(q, sizeof q, "exec curl -s -y 20 '%s%s'", base, what); if (syscall(359, (long)p, 0, 0, 0, 0, 0) < 0) return -1; pid = spawn(v, -1, p[1], p[0], -1); close(p[1]); while (at < n - 1 && (k = read(p[0], b + at, n - 1 - at)) > 0) at += k; close(p[0]); b[at] = 0; if (pid > 0) syscall(114, pid, (long)&s, 0, 0, 0, 0); return at; }
static int tun_open(unsigned ip, int port)
{
	char q[60], r[16], tty[] = "/dev/hvc0"; unsigned t[16]; int fd; snprintf(q, sizeof q, "tun %u.%u.%u.%u 10 1280 %d", ip & 255, ip >> 8 & 255, ip >> 16 & 255, ip >> 24, port); if (pico(q, r, 16) < 0 || !r[0]) return -1;
	tty[8] = r[0]; if ((fd = open(tty, O_RDWR | 0400, 0)) < 0) return -1; ioctl(fd, 0x5401, t); t[0] = t[1] = t[3] = 0; ((unsigned char *)t)[17 + 5] = 0; ((unsigned char *)t)[17 + 6] = 1; ioctl(fd, 0x5402, t); write(fd, "\1\0\2\0", 5); return fd;
}
static void tun_write(int fd, const unsigned char *b, int n) { int k; while (n > 0) { if ((k = write(fd, b, n)) <= 0) return; b += k; n -= k; } }
static int service_up(void)
{ int fd; mkdir("/etc/init.d", 0755); fd = open("/etc/init.d/tailscale", O_WRONLY | O_CREAT | O_TRUNC, 0755); if (fd < 0) { perror("/etc/init.d/tailscale"); return 1; } write(fd, "#!/bin/sh\n# made by `tailscale up`; `tailscale down` ends it\nexec tailscale run\n", 82); close(fd); return system("chmod 755 /etc/init.d/tailscale; service tailscale restart > /dev/null") != 0; }
static void service_down(void) { system("service tailscale stop > /dev/null 2>&1; rm -f /etc/init.d/tailscale"); }
static int access_(const char *p) { int fd = open(p, O_RDONLY, 0); if (fd >= 0) close(fd); return fd < 0; }
static void cert_(void) { static char b[120]; const char *e = getenv("SSL_CERT_FILE"); if (!e && !access_("/etc/tailscale/roots")) e = "/etc/tailscale/roots"; if (e) snprintf(b, sizeof b, "SSL_CERT_FILE=%s", e), env_[2] = b; }	/* a server of your own may have a certificate of your own: tools/mkroots.py */
