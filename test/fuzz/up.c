/* The files that `update` takes, against the code that reads them: boot/update.c before Linux, user/update.c in it.
 * A flash of 4 MB lies in memory at its real address. First some cases that have to come out right, then random ones. See run.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "../../boot/update.c"
#include "up.h"
struct stubs stubs; uint64_t clock_us;
static const uint8_t *flash_; static int bad;
void flash_range_erase(uint32_t o, size_t n) { memset((void *)(XIP_BASE + o), 0xff, n); }
void flash_range_program(uint32_t o, const uint8_t *d, size_t n) { memcpy((void *)(XIP_BASE + o), d, n); }
static void ok(const char *what, int good) { fprintf(stderr, "%s %s\n", good ? "ok   " : "FAIL ", what); bad |= !good; }
static void record(const uint8_t *file, uint32_t n)	/* the file in one row in /data, and a record that says so */
{
	static struct stage s; uint32_t i, k; uint8_t *at = (uint8_t *)XIP_BASE + 0x210000;
	memset(&s, 0, sizeof s); memcpy(at, file, n); s.len = n;
	for (i = 0; i < n; i += k) k = n - i < 4092 ? n - i : 4092, s.piece[s.n++] = (0x210000 + i) / 4 << 12 | k;
	s.file = crc32(~0u, file, n); s.crc = crc32(~0u, (uint8_t *)&s.n, 16 + s.n * 4); s.magic = STAGE_MAGIC; memcpy((void *)rec, &s, sizeof s);
}
static bool gate(const uint8_t *file, uint32_t n) { struct head h; record(file, n); memset(ROOM + BLOCK, 0x5a, 64); bool r = right(&h); for (int i = 0; i < 64; i++) if (ROOM[BLOCK + i] != 0x5a) abort(); return r; }
static void cases(void)
{
	uint8_t f[256] = "PICOUP01test"; struct head *h = (void *)f; uint32_t i;
	ok("no blocks at all is no system", !gate(f, sizeof *h));	/* the boot stage would have been replaced by what lay in memory */
	h->blocks = 1; h->len = BLOCK; ((uint8_t *)XIP_BASE)[0] = 0;	/* what is read after the end: a vector table begins with 0 */
	i = 4; memcpy(f + sizeof *h, &i, 4); memset(f + sizeof *h + 4, 0, 4); ok("empty blocks up to the end of the file", !gate(f, sizeof *h + 8));	/* an alarm ends the test when it does not come back */
}
int LLVMFuzzerInitialize(int *c, char ***v)
{
	mmap((void *)0x10000000, 0x400000, 3, 0x32, -1, 0); mmap((void *)0x20000000, 0x90000, 3, 0x32, -1, 0); memset((void *)0x10000000, 0xff, 0x400000); flash_ = (void *)0x10000000;
	alarm(20); cases(); if (walk()) bad = 1; alarm(0); if (bad) exit(1); return 0;
}
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	static uint8_t f[70000]; struct head *h = (void *)f; uint32_t i, l; if (n < 2 || n > 60000) return 0;
	if (d[0] & 1) {	/* a packed block, straight into a room that has nothing behind it */
		struct in s; uint32_t room = d[0] & 2 ? BLOCK : d[1] * 8; uint8_t *o = malloc(room + !room); record(d + 2, n - 2); seek(&s, 0); unpack(&s, o, room); free(o); return 0;
	}
	if (d[0] & 2) return flashwalk(d + 2, n - 2);
	memcpy(f, "PICOUP01x", 10); h->blocks = d[1] % 5; h->len = h->blocks * BLOCK; memcpy(f + sizeof *h, d + 2, n - 2); l = sizeof *h + n - 2;	/* whole files, with a head that fits */
	if (d[0] & 4) memcpy(f, d + 2, n - 2 < sizeof *h ? n - 2 : sizeof *h);
	for (i = 0; i < h->blocks && i < 5; i++) if (d[0] & 8 && l >= sizeof *h + 4 * i + 4) { f[sizeof *h + 4 * i + 2] = f[sizeof *h + 4 * i + 3] = 0; }
	gate(f, l); return 0;
}
