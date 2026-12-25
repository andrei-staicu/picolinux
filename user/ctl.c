/* requests to core 1, small files */
#include "pico.h"
long pico(const char *q, char *r, u32 max)
{
	int fd = sys(NR_open, "/dev/pico", 2, 0); long n;
	if (fd < 0) return fd;
	n = sys(NR_write, fd, q, strlen(q));
	if (n >= 0 && r) { n = sys(NR_read, fd, r, max - 1); r[n > 0 ? n : 0] = 0; }
	sys(NR_close, fd); return n;
}
long load(const char *p, char *b, u32 n)
{ int fd = sys(NR_open, p, 0, 0); long r; if (fd < 0) return fd; r = sys(NR_read, fd, b, n - 1); b[r > 0 ? r : 0] = 0; sys(NR_close, fd); return r; }
int store(const char *p, const char *b, u32 n)
{ int fd = sys(NR_open, p, 01101, 0600); long r; if (fd < 0) return fail(p, fd); r = sys(NR_write, fd, b, n); sys(NR_close, fd); return r < 0 ? fail(p, r) : 0; }
