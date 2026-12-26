/* Loads a program made by cc under user-mode QEMU: what fs/binfmt_flat.c does, plus the library at its place. */
#include "../user/pico.h"
void *memcpy(void *d, const void *s, size_t n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }
static u32 be(const u8 *p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static u32 file(const char *p, char *to, u32 room) { int fd = sys(NR_open, p, 0, 0); u32 n = 0; long r; if (fd < 0) return 0; while (n < room && (r = sys(NR_read, fd, to + n, room - n)) > 0) n += r; sys(NR_close, fd); return n; }
int cmain(int argc, char **argv, char **envp)
{
	static char buf[300000]; u8 *h = (u8 *)buf, *m; u32 ds, de, be_, rs, rn, i, text; static u32 args[3]; const char *l = "/lib/libc.bin";
	m = (u8 *)sys(NR_mmap2, 0x10160000, 0x10000, 7, 0x32, -1, 0); if (!file(l, (char *)m, 0x10000)) return 126;
	if (!file(argv[1], buf, sizeof buf)) return 127;
	ds = be(h + 12); de = be(h + 16); be_ = be(h + 20); rs = be(h + 28); rn = be(h + 32); text = ds - 64;
	m = (u8 *)sys(NR_mmap2, 0, be_ + 65536, 7, 0x22, -1, 0); memcpy(m, h + 64, text); { u8 *d = m + ((text + 32 + 31) & ~31u); d += 1024; memcpy(d, h + ds, de - ds);
	for (i = 0; i < rn; i++) { u32 at = be(h + rs + 4 * i), v; u32 *w = (u32 *)(at < text ? m + at : d + at - text); v = __builtin_bswap32(*w); if (v) *w = v < text ? (u32)m + v : (u32)d + v - text; }
	{ static u32 st[4]; register u32 r10 __asm__("r10"); u32 go = (u32)m + be(h + 8) - 64; (void)st; args[0] = argc - 1; args[1] = (u32)(argv + 1); args[2] = (u32)envp; r10 = (u32)d; __asm__ volatile("push {%1}\n push {%2}\n push {%3}\n bx %0" : : "r"(go), "r"(args[2]), "r"(args[1]), "r"(args[0]), "r"(r10)); } }
	return 0;
}
