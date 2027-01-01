/* Commands to the radio chip and what it says. The board's second core carries the packets: u16 length, u8 kind, u8 0, then the packet. */
enum { CMD = 1, DATA = 2, EVENT = 4 };
static int radio = -1; static u8 frame[512]; static u32 have; static u8 me_[6]; static u32 credits, chunk; static volatile int over;
static void event(const u8 *e, u32 n); static void data(const u8 *d, u32 n);
static u32 le16(const u8 *p) { return p[0] | p[1] << 8; }
static void put(int kind, const u8 *p, u32 n) { u8 b[300]; if (n > 290) return; b[0] = n; b[1] = n >> 8; b[2] = kind; b[3] = 0; memcpy(b + 4, p, n); for (u32 at = 0; at < n + 4; ) { int r = write(radio, b + at, n + 4 - at); if (r <= 0) { over = 1; return; } at += r; } }
/* Waits for one packet, ms at most, and gives it to event() or data(). Without `all` only what has to go on is looked at: answers to commands. */
static u8 answer[260]; static u32 nanswer, wanted;
static int step(int ms)	/* 1: there was a packet; 0: the time is over; -1: the radio is gone */
{
	for (;;) {
		u32 want = have < 4 ? 4 : 4 + le16(frame); int r; struct pollfd p = { radio, POLLIN, 0 };
		if (have >= 4 && have == want) {
			have = 0; u8 *f = frame + 4; u32 n = want - 4; if (frame[2] == DATA) data(f, n);
			else if (frame[2] == EVENT && n >= 2 && f[1] + 2u <= n) { n = f[1] + 2; if (f[0] == 14 && n >= 6 && le16(f + 3) == wanted) { nanswer = n - 5; memcpy(answer, f + 5, nanswer); wanted = 0; } else if (f[0] == 15 && n >= 6 && le16(f + 4) == wanted) { answer[0] = f[2]; nanswer = 1; wanted = 0; } else event(f, n); }
			return 1;
		}
		if (want > sizeof frame) return -1; if ((r = poll(&p, 1, ms)) == 0) return 0; if (r < 0) return over ? -1 : 0; if ((r = read(radio, frame + have, want - have)) <= 0) return -1; have += r;
	}
}
static int cmd(int op, const void *p, int n)	/* its status; what else it says is in answer */
{ u8 b[260]; b[0] = op; b[1] = op >> 8; b[2] = n; if (n) memcpy(b + 3, p, n); nanswer = 0; wanted = op; put(CMD, b, n + 3); for (int i = 0; i < 50 && wanted; i++) if (step(100) < 0) return -1; return wanted || !nanswer ? -1 : answer[0]; }
static int start(void)
{
	static const u8 events[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x3f }, low[8] = { 0x1f }; char r[16], tty[] = "/dev/hvc0"; unsigned t[16]; r[0] = 0;
	if (syscall(201, 0, 0, 0, 0, 0, 0)) { fprintf(stderr, "bluetooth: only root may do this\n"); return 0; }
	if (pico("hci", r, 16) < 0 || r[0] < '1' || r[0] > '9') { fprintf(stderr, errno == 16 ? "bluetooth: another program uses it\n" : errno == 12 ? "bluetooth: not enough memory (see free)\n" : errno == 22 ? "bluetooth: needs PicoLinux 1.16 or newer\n" : "bluetooth: the radio does not answer\n"); return 0; }
	tty[8] = r[0]; if ((radio = open(tty, O_RDWR | 0400, 0)) < 0) { perror("bluetooth"); return 0; } ioctl(radio, 0x5401, t); t[0] = t[1] = t[3] = 0; ((u8 *)t)[17 + 5] = 0; ((u8 *)t)[17 + 6] = 1; ioctl(radio, 0x5402, t);
	if (cmd(0x0c03, 0, 0) || cmd(0x0c01, events, 8) || cmd(0x2001, low, 8) || cmd(0x1009, 0, 0) || nanswer < 7) { fprintf(stderr, "bluetooth: the radio does not answer\n"); return 0; }
	memcpy(me_, answer + 1, 6); if (cmd(0x2002, 0, 0) || nanswer < 4) return 0; chunk = le16(answer + 1); credits = answer[3]; if (!chunk && !cmd(0x1005, 0, 0) && nanswer >= 8) chunk = le16(answer + 1), credits = le16(answer + 4); if (chunk > 251) chunk = 251; return 1;
}
static void address(char *o, const u8 *a) { sprintf(o, "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]); }
