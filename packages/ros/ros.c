/* ros: topics of ROS 2 as lines of text, for shell scripts and programs in any language.
 *   ros pub /room/temperature Float32          every line of the input is a message
 *   ros sub /cmd_vel Twist                     every message is a line of the output
 *   ros pub /odom Odometry sub /cmd_vel Twist  several at once: the lines begin with the topic
 *   ros types                                  what the numbers of a line are
 * -a HOST[:PORT] is the computer with the micro-ROS agent (else the first line of /etc/ros), -n NAME the name of the node, -d N the domain. */
#include <stdlib.h>
#include "ros.h"
static struct ros r; static const char *name[ROS_TOPICS]; static char line[600]; static int fill;
static int numbers(char *s, float *v) { int n = 0; char *e; while (n < 6) { v[n] = strtof(s, &e); if (e == s) break; s = e; n++; } for (int i = n; i < 6; i++) v[i] = 0; return n; }
static int said(char *s, int only)	/* a line of the input */
{
	float v[6]; int i = only; if (r.n > 1) { char *e = strchr(s, ' '); if (!e) return 0; *e = 0; for (i = 0; i < r.n && !(r.topic[i].out && !strcmp(name[i], s)); i++) ; s = e + 1; if (i == r.n) { fprintf(stderr, "ros: no such topic at the beginning of the line\n"); return 0; } }
	if (*r.topic[i].t->pack != 's' && !numbers(s, v)) { if (*s) fprintf(stderr, "ros: no number in: %s\n", s); return 0; }
	return ros_say(&r, i, v, s);
}
static void heard(int i, float *v, char *text)
{
	const char *f; int k, n = 0; if (r.n > 1) printf("%s ", name[i]);
	for (f = r.topic[i].t->pack; *f; f++) { for (k = 0; *f >= '0' && *f <= '9'; f++) k = k * 10 + *f - '0'; if (!k) k = 1; if (strchr("dfibq", *f)) n += k; if (*f == 's') printf("%s", text); }
	for (k = 0; k < n; k++) printf("%s%g", k ? " " : "", v[k]); printf("\n"); fflush(stdout);
}
int main(int c, char **v)
{
	char host[64] = "", text[256]; const char *node = "pico"; int port = 8888, domain = 0, i, k, ins = 0, outs = 0, only = 0, open = 1; float x[6]; char *p; FILE *f;
	if ((f = fopen("/etc/ros", "r"))) { fgets(host, sizeof host, f); fclose(f); host[strcspn(host, " \n")] = 0; }
	for (i = 1; i + 1 < c && v[i][0] == '-'; i += 2) { if (v[i][1] == 'a') { strncpy(host, v[i + 1], 63); } else if (v[i][1] == 'n') node = v[i + 1]; else if (v[i][1] == 'd') domain = atoi(v[i + 1]); else break; }
	if (i < c && !strcmp(v[i], "types")) { for (k = 0; k < (int)ROS_TYPES; k++) printf("%-17s %s\n", ros_types[k].name, ros_types[k].what); return 0; }
	if (i + 2 >= c || (c - i) % 3) { fprintf(stderr, "usage: ros [-a HOST[:PORT]] [-n NAME] [-d DOMAIN] pub|sub TOPIC TYPE ..   or: ros types\n"); return 2; }
	if (!*host) { fprintf(stderr, "ros: where is the agent? -a HOST, or write it into /etc/ros\n"); return 2; }
	if ((p = strchr(host, ':'))) *p = 0, port = atoi(p + 1);
	if (ros_open(&r, host, port, node, domain)) { fprintf(stderr, "ros: %s: %s\n", host, r.why); return 1; }
	for (; i + 2 < c; i += 3) { int out = !strcmp(v[i], "pub"); if (!out && strcmp(v[i], "sub")) { fprintf(stderr, "ros: %s: pub or sub\n", v[i]); return 2; } if ((k = ros_topic(&r, out, v[i + 1], v[i + 2])) < 0) { fprintf(stderr, "ros: %s %s: %s\n", v[i + 1], v[i + 2], r.why); return 1; } name[k] = v[i + 1]; if (out) ins++, only = k; else outs++; }
	while (open || outs) {
		struct pollfd w[2] = { { r.fd, POLLIN, 0 }, { open && ins ? 0 : -1, POLLIN, 0 } }; if (!ins) open = 0; poll(w, 2, -1);
		if (w[1].revents) {
			int n = read(0, line + fill, sizeof line - 1 - fill); if (n <= 0) { open = 0; if (fill) { line[fill] = 0; said(line, only); } } else { char *e; fill += n; line[fill] = 0; while ((e = strchr(line, '\n'))) { *e = 0; if (said(line, only)) goto gone; fill -= e + 1 - line; memmove(line, e + 1, fill + 1); } if (fill == sizeof line - 1) fill = 0; }
		}
		if (w[0].revents) { if ((k = ros_hear(&r, 0, x, text, sizeof text)) == -2) goto gone; if (k >= 0) heard(k, x, text); }
	}
	usleep(200000); ros_close(&r); return 0;
gone:	fprintf(stderr, "ros: %s\n", r.why ? r.why : "the link is gone"); return 1;
}
