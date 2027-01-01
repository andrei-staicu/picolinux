/* bluetooth: who is near, sensors, the board as a sensor, and a line to an app on a telephone. Bluetooth LE only. */
#include <errno.h>
#include <fcntl.h>
#include <pico.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include "p256.h"
#include "hci.h"
#include "smp.h"
#include "gatt.h"
static void stop(int s) { over = 1; }
static u32 millis_(void) { return millis(); }

/* ---- what is in the air ---- */
#define NNEAR 48
static struct near { u8 a[6], kind; signed char rssi; u32 seen, last; char name[22]; } nearby[NNEAR]; static int nnear;
static void (*heard)(struct near *w, const u8 *d, u32 n);	/* d: the fields of an advertisement, each with its length in front */
static const u8 *field(const u8 *d, u32 n, int type, int uuid, u32 *l)
{ for (u32 i = 0; i + 1 < n && d[i] && i + 1 + d[i] <= n; i += 1 + d[i]) if (d[i + 1] == type && (uuid < 0 || (d[i] >= 3 && (int)le16(d + i + 2) == uuid))) { *l = d[i] - 1; return d + i + 2; } return NULL; }
static struct near *who(const u8 *a, int kind)
{ int i, o = 0; for (i = 0; i < nnear; i++) { if (!memcmp(nearby[i].a, a, 6)) return &nearby[i]; if (nearby[i].seen < nearby[o].seen) o = i; } if (nnear < NNEAR) o = nnear++; memset(&nearby[o], 0, sizeof *nearby); memcpy(nearby[o].a, a, 6); nearby[o].kind = kind; return &nearby[o]; }
static void report(const u8 *e, u32 n)	/* kind, kind of address, address, length, fields, strength */
{
	struct near *w; const u8 *f; u32 l, k; if (n < 10 || e[8] + 10u > n) return; w = who(e + 2, e[1]); w->seen = millis_(); w->rssi = e[9 + e[8]];
	if (((f = field(e + 9, e[8], 9, -1, &l)) || (f = field(e + 9, e[8], 8, -1, &l))) && l) { for (k = 0; k < l && k < sizeof w->name - 1; k++) w->name[k] = f[k] < 32 || f[k] == 127 ? '?' : f[k]; w->name[k] = 0; }	/* whoever sends it chose the name: no escape codes */
	if (heard) heard(w, e + 9, e[8]);
}
static int listen_(int on, int ask)	/* half of the time, so that Wi-Fi gets the antenna too */
{ u8 p[7] = { ask, 0x60, 0, 0x30, 0, 0, 0 }, q[2] = { on, 0 }; if (on && cmd(0x200b, p, 7)) goto no; if (cmd(0x200c, q, 2) && on) goto no; return 1; no: fprintf(stderr, "bluetooth: the radio cannot listen\n"); return 0; }
static void connected(const u8 *e, u32 n), gone(void);
static void event(const u8 *e, u32 n)
{
	u32 i;
	if (e[0] == 0x3e && n > 3 && e[2] == 2 && e[3] == 1) report(e + 4, n - 4);
	else if (e[0] == 0x3e && n >= 21 && e[2] == 1) connected(e + 3, n - 3);
	else if (e[0] == 0x3e && n >= 15 && e[2] == 5 && (int)(le16(e + 3) & 0xfff) == handle) smp_key(e + 3);
	else if (e[0] == 0x05 && n >= 6 && (int)(le16(e + 3) & 0xfff) == handle) gone();
	else if (e[0] == 0x08 && n >= 6 && (int)(le16(e + 3) & 0xfff) == handle) smp_encrypted(!e[2] && e[5]);
	else if (e[0] == 0x13) for (i = 0; i < e[2] && 7 + 4 * i <= n; i++) credits += le16(e + 5 + 4 * i);
}
static void wait_(int s) { u32 t = millis_(); while (!over && (!s || millis_() - t < s * 1000u)) if (step(s ? 200 : 1000) < 0) break; }

static int scan(int s)
{
	int i, j; char a[18]; if (!start() || !listen_(1, 1)) return 1; if (isatty(2)) fprintf(stderr, "listening for %d s ..\n", s); wait_(s); listen_(0, 0);
	for (i = 1; i < nnear; i++) { struct near t = nearby[i]; for (j = i; j && nearby[j - 1].rssi < t.rssi; j--) nearby[j] = nearby[j - 1]; nearby[j] = t; }
	for (i = 0; i < nnear; i++) address(a, nearby[i].a), printf("%s %4d dBm  %s\n", a, nearby[i].rssi, nearby[i].name); if (!nnear) printf("nobody\n"); return 0;
}
static const char *sought; static void look(struct near *w, const u8 *d, u32 n) { char a[18]; address(a, w->a); if (!strcasecmp(a, sought) || !strcmp(w->name, sought)) over = 2; }
static int near_(const char *what, int s)
{ int i; sought = what; heard = look; if (!start() || !listen_(1, 1)) return 2; wait_(s); listen_(0, 0); if (over == 2) for (i = 0; i < nnear; i++) { look(&nearby[i], 0, 0); char a[18]; address(a, nearby[i].a); if (!strcasecmp(a, what) || !strcmp(nearby[i].name, what)) { printf("%d dBm\n", nearby[i].rssi); return 0; } } return 1; }

/* ---- sensors: BTHome v2 (bthome.io), and the two formats of the free firmware for Xiaomi's thermometers ---- */
static const struct unit { u8 id, size, signed_, digits; const char *name; } units[] = {
	{ 0x00, 1, 0, 0, "packet" }, { 0x01, 1, 0, 0, "battery" }, { 0x02, 2, 1, 2, "temperature" }, { 0x03, 2, 0, 2, "humidity" }, { 0x04, 3, 0, 2, "pressure" }, { 0x05, 3, 0, 2, "illuminance" }, { 0x06, 2, 0, 2, "mass" }, { 0x07, 2, 0, 2, "mass_lb" },
	{ 0x08, 2, 1, 2, "dew_point" }, { 0x09, 1, 0, 0, "count" }, { 0x0a, 3, 0, 3, "energy" }, { 0x0b, 3, 0, 2, "power" }, { 0x0c, 2, 0, 3, "voltage" }, { 0x0d, 2, 0, 0, "pm25" }, { 0x0e, 2, 0, 0, "pm10" }, { 0x0f, 1, 0, 0, "on" }, { 0x10, 1, 0, 0, "powered" },
	{ 0x11, 1, 0, 0, "opening" }, { 0x12, 2, 0, 0, "co2" }, { 0x13, 2, 0, 0, "tvoc" }, { 0x14, 2, 0, 2, "moisture" }, { 0x15, 1, 0, 0, "battery_low" }, { 0x16, 1, 0, 0, "charging" }, { 0x17, 1, 0, 0, "co" }, { 0x18, 1, 0, 0, "cold" }, { 0x19, 1, 0, 0, "connected" },
	{ 0x1a, 1, 0, 0, "door" }, { 0x1b, 1, 0, 0, "garage_door" }, { 0x1c, 1, 0, 0, "gas_found" }, { 0x1d, 1, 0, 0, "heat" }, { 0x1e, 1, 0, 0, "light" }, { 0x1f, 1, 0, 0, "unlocked" }, { 0x20, 1, 0, 0, "wet" }, { 0x21, 1, 0, 0, "motion" }, { 0x22, 1, 0, 0, "moving" },
	{ 0x23, 1, 0, 0, "occupied" }, { 0x24, 1, 0, 0, "plug" }, { 0x25, 1, 0, 0, "home" }, { 0x26, 1, 0, 0, "problem" }, { 0x27, 1, 0, 0, "running" }, { 0x28, 1, 0, 0, "safe" }, { 0x29, 1, 0, 0, "smoke" }, { 0x2a, 1, 0, 0, "sound" }, { 0x2b, 1, 0, 0, "tamper" },
	{ 0x2c, 1, 0, 0, "vibration" }, { 0x2d, 1, 0, 0, "window" }, { 0x2e, 1, 0, 0, "humidity" }, { 0x2f, 1, 0, 0, "moisture" }, { 0x3a, 1, 0, 0, "button" }, { 0x3c, 2, 0, 0, "dimmer" }, { 0x3d, 2, 0, 0, "count" }, { 0x3e, 4, 0, 0, "count" }, { 0x3f, 2, 1, 1, "rotation" },
	{ 0x40, 2, 0, 0, "distance_mm" }, { 0x41, 2, 0, 1, "distance" }, { 0x42, 3, 0, 3, "duration" }, { 0x43, 2, 0, 3, "current" }, { 0x44, 2, 0, 2, "speed" }, { 0x45, 2, 1, 1, "temperature" }, { 0x46, 1, 0, 1, "uv" }, { 0x47, 2, 0, 1, "volume" }, { 0x48, 2, 0, 0, "volume_ml" },
	{ 0x49, 2, 0, 3, "flow" }, { 0x4a, 2, 0, 1, "voltage" }, { 0x4b, 3, 0, 3, "gas" }, { 0x4c, 4, 0, 3, "gas" }, { 0x4d, 4, 0, 3, "energy" }, { 0x4e, 4, 0, 3, "volume" }, { 0x4f, 4, 0, 3, "water" }, { 0x50, 4, 0, 0, "time" }, { 0x51, 2, 0, 3, "acceleration" }, { 0x52, 2, 0, 3, "gyroscope" },
	{ 0x55, 4, 0, 3, "stored" }, { 0x56, 2, 0, 0, "conductivity" }, { 0x57, 1, 1, 0, "temperature" }, { 0x59, 1, 1, 0, "count" }, { 0x5a, 2, 1, 0, "count" }, { 0x5b, 4, 1, 0, "count" }, { 0x5c, 4, 1, 2, "power" }, { 0x5d, 2, 1, 3, "current" }, { 0x5e, 2, 0, 2, "direction" }, { 0x5f, 2, 0, 1, "rain" } };
#define NUNIT (int)(sizeof units / sizeof *units)
static int todo_, readings; static char line[400]; static u32 nline;
static void say_(const char *name, int v, int digits, int sign)
{ u32 m = sign && v < 0 ? -v : v, d = 1; int i; for (i = 0; i < digits; i++) d *= 10; if (nline > sizeof line - 40) return; nline += sprintf(line + nline, digits ? " %s=%s%u.%0*u" : " %s=%s%u", name, sign && v < 0 ? "-" : "", m / d, digits, m % d); }
static void tell(struct near *w, const u8 *d, u32 n)
{
	const u8 *f; u32 l, i, h = 5381; int k, v; char a[18]; nline = 0;
	if ((f = field(d, n, 0x16, 0xfcd2, &l)) && l > 3) {
		if (f[2] >> 5 != 2) return; if (f[2] & 1) { say_("encrypted", 1, 0, 0); goto out; }
		for (i = 3; i < l; ) {
			int id = f[i++]; if (id == 0x53 || id == 0x54) { if (i >= l || i + 1 + f[i] > l) break; if (nline < 60) { nline += sprintf(line + nline, id == 0x53 ? " text=" : " raw="); for (k = 1; k <= f[i]; k++) if (id == 0x53) line[nline++] = f[i + k] <= 32 || f[i + k] == 127 ? '_' : f[i + k]; else nline += sprintf(line + nline, "%02x", f[i + k]); } i += 1 + f[i]; continue; }
			for (k = 0; k < NUNIT && units[k].id != id; k++) ; if (k == NUNIT || i + units[k].size > l) break;	/* what follows something unknown cannot be read */
			for (v = 0, h = units[k].size; h--; ) v = v << 8 | f[i + h]; if (units[k].signed_ && units[k].size < 4) v = v << (32 - 8 * units[k].size) >> (32 - 8 * units[k].size); i += units[k].size; if (id) say_(units[k].name, v, units[k].digits, units[k].signed_);
		}
	} else if ((f = field(d, n, 0x16, 0x181a, &l)) && l == 17) { say_("temperature", (short)le16(f + 8), 2, 1); say_("humidity", le16(f + 10), 2, 0); say_("voltage", le16(f + 12), 3, 0); say_("battery", f[14], 0, 0); }
	else if (f && l == 15) { say_("temperature", (short)(f[8] << 8 | f[9]), 1, 1); say_("humidity", f[10], 0, 0); say_("battery", f[11], 0, 0); say_("voltage", f[12] << 8 | f[13], 3, 0); }
out:	if (!nline) return; for (h = 5381, i = 0; i < l; i++) h = h * 33 ^ f[i]; h |= 1; if (h == w->last) return; w->last = h;	/* every reading is sent many times over */
	address(a, w->a); line[nline] = 0; printf("%s %s%s\n", a, w->name[0] ? w->name : "-", line); fflush(stdout); if (todo_ && ++readings == todo_) over = 1;
}
static int sensors(int count, int s) { todo_ = count; heard = tell; if (!start() || !listen_(1, 1)) return 1; wait_(s); listen_(0, 0); return !readings && count; }

/* ---- the board as such a sensor ---- */
static u8 body[24]; static u32 nbody;
static int values(char *t, int id)	/* name=value .. */
{
	char *w, *v, *e; int k, i; nbody = 0; body[nbody++] = 0x40; body[nbody++] = 0; body[nbody++] = id; struct { u8 k; int v; } q[8]; int nq = 0;
	while (*(t += strspn(t, " \t\r\n"))) {
		w = t; t += strcspn(t, " \t\r\n"); if (*t) *t++ = 0; if (!(v = strchr(w, '='))) { fprintf(stderr, "bluetooth: %s: NAME=VALUE is needed\n", w); return 0; } *v++ = 0; double x = strtod(v, &e), m = 1; if (e == v || *e) { fprintf(stderr, "bluetooth: %s: a number is needed\n", v); return 0; }
		for (k = 1; k < NUNIT; k++) if (!strcmp(units[k].name, w)) { double lo = 0, hi = units[k].size == 4 ? 2147483000.0 : (double)(1u << 8 * units[k].size) - 1; for (m = 1, i = 0; i < units[k].digits; i++) m *= 10; if (units[k].signed_) lo = units[k].size == 4 ? -hi : -(double)(1u << (8 * units[k].size - 1)), hi = units[k].size == 4 ? hi : -lo - 1; if (x * m >= lo - .5 && x * m <= hi + .5) break; m = 0; }
		if (k == NUNIT) { fprintf(stderr, m ? "bluetooth: %s is not among the quantities (bluetooth send)\n" : "bluetooth: %s: this number does not fit\n", w); return 0; } if (nq == 8) { fprintf(stderr, "bluetooth: at most 8 values\n"); return 0; }
		for (i = nq++; i && q[i - 1].k > k; i--) q[i] = q[i - 1]; q[i].k = k; q[i].v = (int)(x * m + (x < 0 ? -.5 : .5));
	}
	for (i = 0; i < nq; i++) { const struct unit *u = &units[q[i].k]; if (nbody + 1 + u->size > 24) { fprintf(stderr, "bluetooth: too many values for one packet\n"); return 0; } body[nbody++] = u->id; for (k = 0; k < u->size; k++) body[nbody++] = q[i].v >> 8 * k; }	/* the order is part of the format */
	return nq;
}
static int speak(int kind, const u8 *d, int nd)	/* 31 bytes are in one advertisement, the name is in the second that a listener can ask for */
{
	u8 p[15] = { 0xa0, 0, 0xf0, 0, kind, 0, 0, 0, 0, 0, 0, 0, 0, 7, 0 }, b[32] = { 0 }, off = 0, on = 1; int n = strlen(name_); cmd(0x200a, &off, 1); if (cmd(0x2006, p, 15)) goto no;
	b[0] = nd; memcpy(b + 1, d, nd); if (cmd(0x2008, b, 32)) goto no; memset(b, 0, 32); b[0] = n + 2; b[1] = n + 1; b[2] = 9; memcpy(b + 3, name_, n); if (cmd(0x2009, b, 32)) goto no; if (cmd(0x200a, &on, 1)) goto no; return 1;
no:	fprintf(stderr, "bluetooth: the radio cannot send this\n"); return 0;
}
static int send_(char *t, int s)
{
	static char in[300]; u8 d[31] = { 2, 1, 6 }, id = 0; u32 n = 0, at = millis_(); int piped = !strcmp(t, "-"), r, ends = 0; if (!piped && !values(t, 0)) return 1; if (!start()) return 1;
	for (;;) {
		if (!piped || nbody) { d[3] = nbody + 3; d[4] = 0x16; d[5] = 0xd2; d[6] = 0xfc; d[7] = body[0]; memcpy(d + 8, body + 1, nbody - 1); if (!speak(2, d, nbody + 7)) return 1; if (!piped || ends) break; }
		for (nbody = 0; !nbody && !over; ) { struct pollfd p[2] = { { 0, POLLIN, 0 }, { radio, POLLIN, 0 } }; if (poll(p, 2, 1000) <= 0) continue; if (p[1].revents && step(0) < 0) return 1; if (!p[0].revents) continue; if ((r = read(0, in + n, sizeof in - 1 - n)) <= 0) { ends = 1; break; } n += r; in[n] = 0; char *e = strrchr(in, '\n'); if (!e) { if (n == sizeof in - 1) n = 0; continue; } *e = 0; char *l = strrchr(in, '\n'); r = e + 1 - in; values(l ? l + 1 : in, ++id); memmove(in, in + r, n -= r); }
		if (over) return 0; if (ends && !nbody) break;
	}
	if (!s && piped) s = 10; s -= (millis_() - at) / 1000; wait_(s > 0 || !s ? s : 1); return 0;
}

/* ---- a line to an app ---- */
static int far = -1, line_[2] = { 0, 1 }; static int pid;	/* far: a program's terminal */
static u8 flags_[] = { 2, 1, 6, 17, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static void connected(const u8 *e, u32 n)	/* status, handle, role, kind, address */
{ if (e[0]) return; handle = le16(e + 1) & 0xfff; peer[0] = e[4] & 1; turn(peer + 1, e + 5, 6); memset(&sm, 0, sizeof sm); mtu = 23; listening = 0; nin = 0; fprintf(stderr, "bluetooth: somebody is here\n"); }
static u32 full; static void gone(void) { handle = -1; credits = full; memset(&sm, 0, sizeof sm); listening = 0; fprintf(stderr, "bluetooth: and has gone\n"); }
static void came(const u8 *d, u32 n) { int r; while (n && (r = write(far >= 0 ? far : line_[1], d, n)) > 0) d += r, n -= r; }
__attribute__((naked, noinline, returns_twice)) static int vfork_(void) { __asm__ volatile("mov r3, r7\n movs r7, #190\n svc 0\n mov r7, r3\n bx lr"); }
static int run(const char *what, int raw)	/* in a terminal of its own, so that it writes at once */
{
	static char dev[] = "/dev/ptyp0", sh[] = "-sh", c[] = "-c"; const char *a[] = { what ? "sh" : sh, what ? c : NULL, what, NULL }; static const char *env[] = { "PATH=/usr/local/bin:/bin", "HOME=/root", "USER=root", "TERM=xterm", NULL }; int i, t; unsigned m[16];
	for (i = 0; i < 4; i++) { dev[5] = 'p'; dev[9] = '0' + i; if ((far = open(dev, O_RDWR | 0400, 0)) >= 0) break; } if (far < 0) { fprintf(stderr, "bluetooth: no terminal is free\n"); return 0; } dev[5] = 't';
	if (raw) { t = open(dev, O_RDWR | 0400, 0); ioctl(t, 0x5401, m); m[1] = m[3] = 0; m[0] &= ~0x5c0u; ioctl(t, 0x5402, m); line_[0] = t; }
	if (!(pid = vfork_())) { syscall(66, 0, 0, 0, 0, 0, 0); if ((t = open(dev, O_RDWR, 0)) < 0) syscall(1, 126, 0, 0, 0, 0, 0); ioctl(t, 0x540e, 0); for (i = 0; i < 3; i++) syscall(63, t, i, 0, 0, 0, 0); if (t > 2) syscall(6, t, 0, 0, 0, 0, 0); syscall(6, radio, 0, 0, 0, 0, 0); syscall(6, far, 0, 0, 0, 0, 0); syscall(11, (long)"/bin/sh", (long)a, (long)env, 0, 0, 0); syscall(1, 127, 0, 0, 0, 0, 0); } return pid > 0;
}
static int serial(const char *what, int shell)
{
	static u8 b[MTU]; u8 st; int r, on = 0, fd; phones_load(); memcpy(flags_ + 5, UART, 16); if (!start()) return 1; full = credits; if (shell || what) { if (!run(what, !shell)) return 1; } fd = far >= 0 ? far : 0;
	fprintf(stderr, "bluetooth: waiting as %s\n", name_);
	while (!over) {
		if (handle < 0 && !on) { if (!speak(0, flags_, 21)) return 1; on = 1; } else if (handle >= 0) on = 0;
		struct pollfd p[2] = { { radio, POLLIN, 0 }, { handle >= 0 && sm.safe && listening && credits ? fd : -1, POLLIN, 0 } }; if (pid && syscall(114, pid, (long)&st, 1, 0, 0, 0) == pid) pid = 0; r = poll(p, 2, 1000); if (r < 0) continue;
		if (p[1].revents) { u32 m = mtu - 3 < 244 ? mtu - 3 : 244; if ((r = read(fd, b + 3, m)) > 0) { b[0] = 0x1b; b[1] = H_TX; b[2] = 0; l2cap(4, b, r + 3); } else if (r != -1 || errno != 11) break; }
		if (p[0].revents && step(0) < 0) { fprintf(stderr, "bluetooth: the radio is gone\n"); break; } if (have) step(200); if (far >= 0 && !pid && !(p[1].revents & POLLIN)) break;
	}
	if (pid > 0) syscall(37, -pid, 1, 0, 0, 0, 0); if (handle >= 0) { u8 q[3] = { handle, handle >> 8, 0x13 }; cmd(0x0406, q, 3); for (r = 0; handle >= 0 && r < 10; r++) step(100); } return 0;
}
int main(int c, char **v)
{
	const char *k = c > 1 ? v[1] : ""; static char t[300]; int i = 2, count = 0, s; u32 n; signal(SIGINT, stop); signal(SIGTERM, stop); signal(1, stop); { int f = open("/etc/hostname", O_RDONLY, 0); if (f >= 0) { int r = read(f, name_, 20); name_[r > 0 ? r : 0] = 0; name_[strcspn(name_, "\n")] = 0; close(f); } if (!name_[0]) strcpy(name_, "PicoLinux"); }
	while (i + 1 < c && v[i][0] == '-' && v[i][1] == 'n' && !v[i][2]) { if (!strcmp(k, "sensors")) count = atoi(v[i + 1]); else { strncpy(name_, v[i + 1], 20); name_[20] = 0; } i += 2; }
	s = c > i ? atoi(v[i]) : 0;
	if (!strcmp(k, "scan")) return scan(s > 0 ? s : 6);
	if (!strcmp(k, "sensors")) return sensors(count, s);
	if (!strcmp(k, "near") && c > i) return near_(v[i], c > i + 1 ? atoi(v[i + 1]) : 10);
	if (!strcmp(k, "send")) { if (c == i) { printf("bluetooth send [-n NAME] QUANTITY=VALUE .. [SECONDS]   or - for a line with them at a time. The quantities:"); for (i = 1, n = 99; i < NUNIT; i++) { int j; for (j = 1; j < i && strcmp(units[i].name, units[j].name); j++) ; if (j < i) continue; n += strlen(units[i].name) + 1; if (n > 76) printf("\n "), n = strlen(units[i].name) + 1; printf(" %s", units[i].name); } printf("\n"); return 1; }
		s = c > i + 1 && !strchr(v[c - 1], '=') ? atoi(v[--c]) : 0; for (; i < c; i++) if (strlen(t) + strlen(v[i]) < sizeof t - 2) strcat(t, v[i]), strcat(t, strcmp(v[i], "-") ? " " : ""); return send_(t, s); }
	if (!strcmp(k, "serial") || !strcmp(k, "terminal")) { for (; i < c; i++) if (strlen(t) + strlen(v[i]) < sizeof t - 2) { if (*t) strcat(t, " "); strcat(t, v[i]); } return serial(*t ? t : NULL, *k == 't'); }
	if (!strcmp(k, "forget")) { unlink(KNOWN); return 0; }
	fprintf(stderr, "usage: bluetooth scan [SECONDS]                       who is near, the nearest first\n"
		"       bluetooth near ADDRESS|NAME [SECONDS]          is it there? for scripts: the answer is the exit status\n"
		"       bluetooth sensors [-n COUNT] [SECONDS]         a line for each new reading of BTHome sensors\n"
		"       bluetooth send [-n NAME] temperature=21.5 ..   the board as such a sensor; alone: all quantities\n"
		"       bluetooth serial [-n NAME] [COMMAND]           what an app for the Nordic UART service sends and gets\n"
		"       bluetooth terminal [-n NAME]                   the command line for such an app\n"
		"       bluetooth forget                               telephones have to type the six digits again\n"); return 1;
}
