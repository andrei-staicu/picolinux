/* tailscale: the commands. They write down what the program that stays (tailscaled.c) should do, and show what it says. */
#include <fcntl.h>
#include <pico.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define DIR_ "/etc/tailscale"
#define STATUS "/tmp/.tailscale"
static char server[100] = "https://controlplane.tailscale.com", authkey[100], hostname[32]; static const char *dir = DIR_;
static const char *strpbrk_(const char *s) { for (; *s; s++) if (*s <= ' ' || *s == '"' || *s == '\\' || *s > 126) return s; return NULL; }
static void own_name(char *b, int n) { int fd = open("/etc/hostname", O_RDONLY, 0); int k = fd < 0 ? -1 : read(fd, b, n - 1); if (fd >= 0) close(fd); b[k > 0 ? k : 0] = 0; b[strcspn(b, "\n \"\\")] = 0; if (!b[0]) strcpy(b, "pico"); }
static char *path(const char *n) { static char b[100]; snprintf(b, sizeof b, "%s/%s", dir, n); return b; }
static int keep(const char *name, const void *d, int n) { char a[110]; int fd; snprintf(a, sizeof a, "%s.new", path(name)); fd = open(a, O_WRONLY | O_CREAT | O_TRUNC, 0600); if (fd < 0) return -1; n = write(fd, d, n) != n; close(fd); return n ? -1 : rename(a, path(name)); }
static void load_(void)
{
	char b[400], *p, *e; int fd = open(path("conf"), O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, b, 399); if (fd >= 0) close(fd); b[n > 0 ? n : 0] = 0;
	for (p = b; *p; p = e) { e = p + strcspn(p, "\n"); if (*e) *e++ = 0; if (!strncmp(p, "server ", 7)) snprintf(server, sizeof server, "%s", p + 7); if (!strncmp(p, "authkey ", 8)) snprintf(authkey, sizeof authkey, "%s", p + 8); if (!strncmp(p, "hostname ", 9)) snprintf(hostname, sizeof hostname, "%s", p + 9); }
	if (!hostname[0]) own_name(hostname, sizeof hostname);
}
static void end_(void)	/* while it runs there may be too little memory for a shell, so this needs none: the script goes first, then the program with its helpers */
{
	char b[40]; int i, n, fd, k, found; unlink("/etc/init.d/tailscale"); for (k = 0; k < 30; k++) {
		for (found = 0, i = 2; i < 4096; i++) { snprintf(b, sizeof b, "/proc/%d/stat", i); if ((fd = open(b, O_RDONLY, 0)) < 0) continue; n = read(fd, b, 39); close(fd); b[n > 0 ? n : 0] = 0; if (strstr(b, "(tailscaled)")) found = 1, syscall(37, k < 15 ? -i : i, k < 15 ? 15 : 9, 0, 0, 0, 0); }
		if (!found) return; usleep(200000); }
}
static int service_up(void)
{ int fd; end_(); mkdir("/etc/init.d", 0755); fd = open("/etc/init.d/tailscale", O_WRONLY | O_CREAT | O_TRUNC, 0755); if (fd < 0) { perror("/etc/init.d/tailscale"); return 1; } write(fd, "#!/bin/sh\n# made by `tailscale up`; `tailscale down` ends it\nexec tailscaled\n", 77); close(fd); return system("chmod 755 /etc/init.d/tailscale; service tailscale stop > /dev/null 2>&1; rm -f /tmp/.tailscale; service tailscale start") != 0; }
static void service_down(void) { end_(); system("service tailscale stop > /dev/null 2>&1; rm -f /etc/init.d/tailscale"); }
static int shown(char *b, int n, char **l)	/* the status file in lines */
{ int fd = open(STATUS, O_RDONLY, 0), i; if (fd < 0) return -1; n = read(fd, b, n - 1); close(fd); if (n <= 0) return -1; b[n] = 0; for (i = 0; i < 4; i++) { l[i] = b; b += strcspn(b, "\n"); if (*b) *b++ = 0; } l[4] = b; return 0; }
int main(int c, char **v)
{
	char *b = malloc(6000); char *l[5]; if (!b) return 1; const char *k = c > 1 ? v[1] : "status"; int i;
	if (!strcmp(k, "up")) {
		char o[400]; int n = 0, told = 0; if (syscall(201, 0, 0, 0, 0, 0, 0)) { fprintf(stderr, "tailscale: only root may do this\n"); return 1; } mkdir(dir, 0700); load_(); for (i = 2; i < c; i++) { char *q = strchr(v[i], '='), *x = q ? q + 1 : i + 1 < c ? v[++i] : ""; const char *w = q ? v[i] : v[i - 1]; if (strpbrk_(x) || strlen(x) > 90) { fprintf(stderr, "tailscale: what is '%s'?\n", x); return 1; }
			if (!strncmp(w, "--login-server", 14)) snprintf(server, sizeof server, "%s", x); else if (!strncmp(w, "--authkey", 9) || !strncmp(w, "--auth-key", 10)) snprintf(authkey, sizeof authkey, "%s", x); else if (!strncmp(w, "--hostname", 10)) snprintf(hostname, sizeof hostname, "%s", x); else { fprintf(stderr, "usage: tailscale up [--login-server URL] [--authkey KEY] [--hostname NAME]\n"); return 1; } }
		n = snprintf(o, sizeof o, "server %s\nhostname %s\n", server, hostname); if (authkey[0]) n += snprintf(o + n, sizeof o - n, "authkey %s\n", authkey); if (keep("conf", o, n)) { perror(dir); return 1; }
		if (service_up()) { fprintf(stderr, "tailscale: the service did not start\n"); return 1; }
		for (i = 0; i < 900; i++) { char was[120]; sleep(1); if (shown(b, 6000, l)) continue; if (l[1][0] != '-' && !told) printf("\nTo let this board into your tailnet, open:\n\n	%s\n\n", l[1]), fflush(stdout), told = 1; if (!strcmp(l[0], "running")) { printf("The board is %s, %s\nssh root@%s, from every computer of your tailnet\n", l[2], l[3], l[2]); return 0; } if (strcmp(was, l[0]) && !told && i > 3) printf("%s ..\n", l[0]), fflush(stdout); snprintf(was, sizeof was, "%s", l[0]); }
		fprintf(stderr, "tailscale: not yet; it goes on trying: tailscale status\n"); return 1;
	}
	if (!strcmp(k, "down") || !strcmp(k, "logout")) { if (syscall(201, 0, 0, 0, 0, 0, 0)) { fprintf(stderr, "tailscale: only root may do this\n"); return 1; } service_down(); unlink(STATUS); if (k[0] == 'l') { unlink(path("keys")); unlink(path("conf")); printf("The keys of this board are gone. Remove it in the admin console, too: Machines.\n"); } return 0; }
	if (!strcmp(k, "status") || !strcmp(k, "ip")) { if (shown(b, 6000, l)) { fprintf(stderr, "tailscale: not running; tailscale up\n"); return 1; } if (k[0] == 'i') { puts(l[2]); return l[2][0] == '-'; } printf("%-16s %-28s this board, %s\n%s", l[2], l[3], l[0], l[4]); if (l[1][0] != '-') printf("To let it in, open: %s\n", l[1]); return 0; }
	fprintf(stderr, "usage: tailscale up | status | ip | down | logout\n"); return 1;
}
