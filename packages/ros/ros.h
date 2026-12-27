#pragma once
/* A node of ROS 2 on this board, in one header. It speaks DDS-XRCE, the protocol of micro-ROS, over TCP with the micro-ROS agent, which
 * runs on a computer of the robot:   docker run -it --rm --net=host microros/micro-ros-agent:jazzy tcp4 --port 8888
 *
 *   struct ros r; ros_open(&r, "10.0.0.5", 8888, "wheels", 0);
 *   int odom = ros_topic(&r, 1, "/odom", "Odometry"), cmd = ros_topic(&r, 0, "/cmd_vel", "Twist");      1: we publish, 0: we listen
 *   float now[5] = { x, y, heading, v, w }; ros_say(&r, odom, now, NULL);
 *   float want[2]; if (ros_hear(&r, 20, want, NULL, 0) == cmd) ..
 *
 * A message is a row of numbers (and one text for String): only the fields that a small robot has. Times, frames and covariances
 * are filled in here. At most ROS_TOPICS topics; a message may have about 1 KB. */
#include <math.h>
#include <net.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifndef ROS_TOPICS
#define ROS_TOPICS 8
#endif
#define ROS_ROOM 1024
/* What the fields are: d and f numbers of 8 and 4 bytes, i a whole number, b yes or no, s a text, H time and frame, c the second frame,
 * q an angle that becomes a quaternion, z 8 bytes of zero, m minus one ("not known"); a number in front repeats. */
static const struct ros_type { const char *name, *pack, *full, *what; } ros_types[] = {
	{ "String", "s", "std_msgs", "TEXT" }, { "Bool", "b", "std_msgs", "0 or 1" }, { "Int32", "i", "std_msgs", "N" }, { "Float32", "f", "std_msgs", "X" }, { "Float64", "d", "std_msgs", "X" },
	{ "Twist", "d4zd", "geometry_msgs", "FORWARD TURN, in m/s and rad/s" }, { "TwistStamped", "Hd4zd", "geometry_msgs", "FORWARD TURN" }, { "Vector3", "3d", "geometry_msgs", "X Y Z" }, { "Point", "3d", "geometry_msgs", "X Y Z" },
	{ "Odometry", "Hc2dzq36zd4zd36z", "nav_msgs", "X Y HEADING FORWARD TURN" }, { "Imu", "H4zm8z3d9z3d9z", "sensor_msgs", "GX GY GZ AX AY AZ, in rad/s and m/s2" },
	{ "Temperature", "Hdz", "sensor_msgs", "CELSIUS" }, { "RelativeHumidity", "Hdz", "sensor_msgs", "0 to 1" }, { "MagneticField", "H3d9z", "sensor_msgs", "X Y Z, in tesla" } };
#define ROS_TYPES (sizeof ros_types / sizeof *ros_types)
struct ros {
	int fd, n; const char *why;	/* what went wrong, for people */
	unsigned short seq[2], heard, asked;	/* of our stream, of the agent's reliable one */
	struct { const struct ros_type *t; int out; } topic[ROS_TOPICS];
	char frame[24], child[24];	/* in messages with a header */
	int len, got, at; unsigned char buf[ROS_ROOM], in[ROS_ROOM + 2];
};
static void ros_align(struct ros *r, int from, int to) { while ((r->len - from) % to) r->buf[r->len++] = 0; }
static void ros_put(struct ros *r, const void *p, int n) { memcpy(r->buf + r->len, p, n); r->len += n; }
static void ros_u8(struct ros *r, int v) { r->buf[r->len++] = v; }
static void ros_u16(struct ros *r, int v) { ros_u8(r, v); ros_u8(r, v >> 8); }
static void ros_u32(struct ros *r, int from, unsigned v) { ros_align(r, from, 4); ros_u16(r, v); ros_u16(r, v >> 16); }
static void ros_text(struct ros *r, int from, const char *s) { int n = strlen(s) + 1; ros_u32(r, from, n); ros_put(r, s, n); }
/* A number of 8 bytes from one of 4, without the compiler's help: `cc` on the board has only the short kind. */
static void ros_f64(struct ros *r, int from, float x)
{
	unsigned u, e; memcpy(&u, &x, 4); ros_align(r, from, 8); e = u >> 23 & 255; ros_u32(r, from, u << 29);
	ros_u32(r, from, (u & 0x80000000u) | (e ? (e == 255 ? 2047 : e + 896) << 20 : 0) | (e ? (u & 0x7fffff) >> 3 : 0)); if (!e) memset(r->buf + r->len - 8, 0, 7);
}
static float ros_from64(const unsigned char *p)
{
	unsigned lo, hi, u; int e; float x; memcpy(&lo, p, 4); memcpy(&hi, p + 4, 4); e = (int)(hi >> 20 & 2047) - 896;
	u = hi & 0x80000000u; if (e >= 255) u |= 0x7f800000; else if (e > 0) u |= (unsigned)e << 23 | (hi & 0xfffff) << 3 | lo >> 29; memcpy(&x, &u, 4); return x;
}
/* ---- messages of the protocol: length (2), session, stream, number (2), then parts of 4 + length bytes ---- */
static int ros_begin(struct ros *r, int stream, int what, int flags)	/* returns where the part's length goes */
{ r->len = 0; ros_u16(r, 0); ros_u8(r, stream < 0 ? 0x80 : 0x81); ros_u8(r, stream < 0 ? 0 : stream); ros_u16(r, stream == 1 ? r->seq[0]++ : 0); ros_u8(r, what); ros_u8(r, flags | 1); ros_u16(r, 0); return r->len; }
static int ros_send(struct ros *r, int part)
{
	int n = r->len - part, i, k; r->buf[part - 2] = n; r->buf[part - 1] = n >> 8; n = r->len - 2; r->buf[0] = n; r->buf[1] = n >> 8;
	for (i = 0; i < r->len; i += k) if ((k = write(r->fd, r->buf + i, r->len - i)) <= 0) { r->why = "the agent has gone"; return -1; }
	return 0;
}
static void ros_id(struct ros *r, int id, int kind) { ros_u8(r, id >> 4); ros_u8(r, id << 4 | kind); }
static void ros_request(struct ros *r, int id, int kind) { if (++r->asked < 10) r->asked = 10; ros_u8(r, r->asked >> 8); ros_u8(r, r->asked); ros_id(r, id, kind); }
/* The next whole message, not later than in so many ms: 1; 0: none; -1: the end. It stays in r->in, from r->at on. */
static int ros_next(struct ros *r, int ms)
{
	unsigned t0 = 0; struct timespec_ { int s, x, ns, y; } t; int n, want, left = ms; if (r->at) { r->got = 0; r->at = 0; }
	syscall(403, 1, (long)&t, 0, 0, 0, 0); t0 = t.s * 1000 + t.ns / 1000000;
	for (;;) {
		struct pollfd p = { r->fd, POLLIN, 0 }; want = r->got < 2 ? 2 - r->got : (r->in[0] | r->in[1] << 8) + 2 - r->got; if (r->got >= 2 && !want) { r->at = 2; return 1; }
		if (r->got >= 2 && want + r->got > (int)sizeof r->in) { r->why = "a message is too long for this board"; return -1; }
		if (poll(&p, 1, left) <= 0) return 0;
		if ((n = read(r->fd, r->in + r->got, want)) <= 0) { r->why = "the agent has gone"; return -1; } r->got += n;
		syscall(403, 1, (long)&t, 0, 0, 0, 0); n = t.s * 1000 + t.ns / 1000000 - t0; left = ms < 0 ? -1 : n < ms ? ms - n : 0;
	}
}
static int ros_ack(struct ros *r) { int p = ros_begin(r, 0, 10, 0); ros_u16(r, r->heard + 1); ros_u16(r, 0); ros_u8(r, 0x80); return ros_send(r, p); }
/* One message is there: finds a part of this kind. The agent numbers its answers and wants to hear that they have arrived. */
static unsigned char *ros_part(struct ros *r, int kind, int *n)
{
	unsigned char *m = r->in + 2, *e = r->in + r->got, *hit = NULL; int stream = m[1], ack = 0;
	if (stream >= 0x80) { r->heard = m[2] | m[3] << 8; ack = 1; }
	for (m += 4; m + 4 <= e; ) { int l = m[2] | m[3] << 8; if (m + 4 + l > e) l = e - m - 4; if (m[0] == kind && !hit) hit = m + 4, *n = l; if (m[0] == 11) ack = 1; m += 4 + ((l + 3) & ~3); }
	if (ack) ros_ack(r); return hit;
}
static int ros_answer(struct ros *r, int kind)	/* waits for the word of the agent about the last request */
{
	int i, n, k; unsigned char *p; for (i = 0; i < 20; i++) {
		if ((k = ros_next(r, 3000)) <= 0) { if (!k) r->why = "the agent does not answer"; return -1; }
		if (!(p = ros_part(r, kind, &n)) || n < 2) continue; if (kind == 5) { if (n < 6 || (p[0] << 8 | p[1]) != r->asked) continue; p += 4; }
		if (p[0] <= 1) return 0; r->why = p[0] == 0x83 ? "the agent refuses: already exists" : "the agent refuses"; return -1;
	}
	r->why = "the agent does not answer"; return -1;
}
static int ros_make(struct ros *r, int id, int kind, const unsigned char *body, int n, int under, int under_kind, int domain)
{
	int p = ros_begin(r, 1, 1, 4);	/* what the agent still has from a program that was cut off is made anew */ ros_request(r, id, kind); ros_u8(r, kind); ros_u8(r, 3); ros_u32(r, 2, n); ros_put(r, body, n);
	if (kind == 1) { ros_align(r, 2, 2); ros_u16(r, domain); } else ros_id(r, under, under_kind); return ros_send(r, p) || ros_answer(r, 5) ? -1 : 0;
}
static const struct ros_type *ros_find(const char *name) { unsigned i; const char *s = strrchr(name, '/'); if (s) name = s + 1; for (i = 0; i < ROS_TYPES; i++) if (!strcmp(ros_types[i].name, name)) return &ros_types[i]; return NULL; }
static int ros_open(struct ros *r, const char *host, int port, const char *node, int domain)	/* 0, or -1 and r->why */
{
	unsigned key = 5381; const char *s; int p; struct ros b; static char me[32]; FILE *f; memset(r, 0, sizeof *r); r->heard = 0xffff; strcpy(r->frame, "odom"); strcpy(r->child, "base_link");
	if ((r->fd = net_connect(host, port)) < 0) { r->why = "nobody answers at that address; is the agent running with tcp4?"; return -1; }
	if ((f = fopen("/etc/hostname", "r"))) { fgets(me, sizeof me, f); fclose(f); } for (s = me; *s; s++) key = key * 33 + *s; for (s = node; *s; s++) key = key * 33 + *s;	/* the same after a restart: the agent forgets the old one */
	p = ros_begin(r, -1, 0, 0); ros_put(r, "XRCE\1\0\1\017", 8); ros_put(r, &key, 4); ros_u8(r, 0x81); ros_u8(r, 0); ros_u16(r, ROS_ROOM - 24); if (ros_send(r, p) || ros_answer(r, 4)) return -1;
	(void)b; { unsigned char t[80]; int n = strlen(node) + 1; if (n > 60) { r->why = "the name of the node is too long"; return -1; } memset(t, 0, sizeof t); t[0] = 1; t[4] = n; memcpy(t + 8, node, n); if (ros_make(r, 1, 1, t, 9 + n, 0, 0, domain)) return -1; }
	return ros_make(r, 1, 3, (unsigned char *)"\0\0", 2, 1, 1, 0) || ros_make(r, 1, 4, (unsigned char *)"\0\0", 2, 1, 1, 0) ? -1 : 0;	/* one publisher and one subscriber for all topics */
}
static int ros_topic(struct ros *r, int out, const char *name, const char *type)	/* the number of the topic, from 0 on, or -1 */
{
	const struct ros_type *t = ros_find(type); unsigned char b[200]; int n, l, id = r->n + 1, p; if (!t) { r->why = "this type is not known here"; return -1; } if (r->n == ROS_TOPICS || strlen(name) > 80) { r->why = "too many topics, or a name that is too long"; return -1; }
	memset(b, 0, sizeof b); l = snprintf((char *)b + 4, 90, "rt%s%s", *name == '/' ? "" : "/", name) + 1; b[0] = l; n = 4 + l; b[n++] = 0; b[n++] = 1; n = (n + 3) & ~3; l = snprintf((char *)b + n + 4, 80, "%s::msg::dds_::%s_", t->full, t->name) + 1; b[n] = l; n += 4 + l;
	if (ros_make(r, id, 2, b, n, 1, 1, 0)) return -1;
	/* what we publish is sent again when it got lost, what we hear may come from anybody: the newest counts */
	memset(b, 0, sizeof b); b[0] = id >> 4; b[1] = id << 4 | 2; b[2] = 1; b[4] = out ? 3 : 2; b[6] = 1; b[8] = out ? 10 : 1; if (ros_make(r, id, out ? 5 : 6, b, out ? 14 : 15, 1, out ? 3 : 4, 0)) return -1;
	if (!out) { p = ros_begin(r, 1, 8, 0); ros_request(r, id, 6); ros_u8(r, 1); ros_u8(r, 0); ros_u8(r, 0); ros_u8(r, 1); ros_u16(r, 0xffff); ros_u16(r, 0); ros_u16(r, 0); ros_u16(r, 0); if (ros_send(r, p)) return -1; }
	r->topic[r->n].t = t; r->topic[r->n].out = out; return r->n++;
}
static int ros_say(struct ros *r, int id, const float *v, const char *text)	/* the numbers in the order of ros_types; 0 or -1 */
{
	const char *f; int k, z, p = ros_begin(r, 1, 7, 0), from; ros_request(r, id + 1, 5); from = r->len;
	for (f = r->topic[id].t->pack; *f; f++) {
		for (k = 0; *f >= '0' && *f <= '9'; f++) k = k * 10 + *f - '0'; if (!k) k = 1;
		while (k--) switch (*f) {
		case 'd': ros_f64(r, from, *v++); break; case 'z': ros_f64(r, from, 0); break; case 'm': ros_f64(r, from, -1); break; case 'f': { unsigned u; memcpy(&u, v++, 4); ros_u32(r, from, u); } break;
		case 'i': ros_u32(r, from, (int)*v++); break; case 'b': ros_u8(r, *v++ != 0); break; case 's': if (strlen(text) > ROS_ROOM - 40) return -1; ros_text(r, from, text); break; case 'c': ros_text(r, from, r->child); break;
		case 'q': ros_f64(r, from, 0); ros_f64(r, from, 0); ros_f64(r, from, sinf(*v / 2)); ros_f64(r, from, cosf(*v / 2)); v++; break;
		case 'H': { int t[4]; syscall(403, 0, (long)t, 0, 0, 0, 0); ros_u32(r, from, t[0]); ros_u32(r, from, t[2]); ros_text(r, from, r->frame); } break;
		}
	}
	(void)z; return ros_send(r, p);
}
/* Waits up to so many ms for a message: returns its topic, and the numbers in v (room for 6) or the text; -1: nothing came, -2: the link is gone. */
static int ros_hear(struct ros *r, int ms, float *v, char *text, int room)
{
	int n, k, id, i; unsigned char *p, *b, *e; const char *f; if ((k = ros_next(r, ms)) <= 0) return k ? -2 : -1;
	if (!(p = ros_part(r, 9, &n)) || n < 4) return -1; id = (p[2] << 4 | p[3] >> 4) - 1; if (id < 0 || id >= r->n || r->topic[id].out) return -1; b = p += 4; e = p + n - 4;
#define ROS_AT(a) { while ((p - b) % (a)) p++; }
	for (f = r->topic[id].t->pack; *f; f++) {
		for (k = 0; *f >= '0' && *f <= '9'; f++) k = k * 10 + *f - '0'; if (!k) k = 1;
		while (k--) switch (*f) {
		case 'd': case 'z': case 'm': ROS_AT(8) if (p + 8 > e) return -1; if (*f == 'd') *v++ = ros_from64(p); p += 8; break;
		case 'f': ROS_AT(4) if (p + 4 > e) return -1; memcpy(v++, p, 4); p += 4; break; case 'i': ROS_AT(4) if (p + 4 > e) return -1; memcpy(&i, p, 4); *v++ = i; p += 4; break;
		case 'b': if (p >= e) return -1; *v++ = *p++; break; case 'q': ROS_AT(8) if (p + 32 > e) return -1; *v++ = 2 * atan2f(ros_from64(p + 16), ros_from64(p + 24)); p += 32; break;
		case 'H': ROS_AT(4) p += 8; /* and its frame */ case 's': case 'c': ROS_AT(4) if (p + 4 > e) return -1; memcpy(&i, p, 4); p += 4; if (i < 0 || i > e - p) return -1; if (*f == 's' && room) { n = i < room ? i : room; memcpy(text, p, n); text[n ? n - 1 : 0] = 0; } p += i; break;
		}
	}
	return id;
}
static void ros_close(struct ros *r) { int p; if (r->fd <= 0) return; p = ros_begin(r, 1, 3, 0); ros_u16(r, 0x0200); ros_u16(r, 0xfeff); ros_send(r, p); close(r->fd); r->fd = 0; }
