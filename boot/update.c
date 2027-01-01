/*
 * Puts a new version of the whole system into flash, before Linux starts. `update` has left the packed image as a file in
 * /data, and a record of where its pieces lie. The old system is not touched before all of the file has been read and
 * found right. A power cut does no harm: the record stays until the end, so the work begins again, and what is written
 * already is only compared. This boot stage itself comes last, out of RAM; if the power goes in those seconds, the chip
 * finds nothing to start and shows its USB drive, and /data is still there.
 *
 * The file: "PICOUP01", version[16], length and blocks of the image, its CRC-32, 0, SHA-256 of all that follows; the packed
 * length of every block; the blocks, 32 KB each, packed with deflate.
 * Or a small one, "PICODL01": its blocks say what is different (small(), and tools/mkdelta.py, which makes it).
 */
#include <string.h>
#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/structs/watchdog.h"
#include "hardware/structs/psm.h"
#include "shm.h"
#include "update.h"
#define BLOCK 32768u
#define SELF 0x60000u			/* the boot stage has no more than this */
#define ROOM ((uint8_t *)(SRAM_BASE + 0x10000))	/* what Linux gets later */
#define FLASH(o) ((const uint8_t *)(XIP_BASE + (o)))
#define rec ((const struct stage *)FLASH(STAGE))
static uint32_t crc32(uint32_t c, const uint8_t *p, uint32_t n)
{
	static const uint32_t t[16] = { 0, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
	for (; n--; p++) c ^= *p, c = c >> 4 ^ t[c & 15], c = c >> 4 ^ t[c & 15];
	return c;
}
/* ---- the file, piece by piece ---- */
struct in { uint32_t i, left, bits; int n; const uint8_t *p; bool end; };
static void next_piece(struct in *s) { if (s->i == rec->n) { s->end = true; s->left = 1; s->p = FLASH(0); return; } s->p = FLASH((rec->piece[s->i] >> 12) * 4); s->left = rec->piece[s->i++] & 4095; }
static void seek(struct in *s, uint32_t pos) { memset(s, 0, sizeof *s); for (;;) { next_piece(s); if (s->end || pos < s->left) break; pos -= s->left; } if (!s->end) s->p += pos, s->left -= pos; }
static uint32_t byte_(struct in *s) { while (!s->left) next_piece(s); s->left--; return *s->p++; }
static void copy(struct in *s, void *d, uint32_t n) { uint8_t *b = d; while (n--) *b++ = byte_(s); }
/* ---- deflate ---- */
static uint32_t bits(struct in *s, int n) { uint32_t v; while (s->n < n) s->bits |= byte_(s) << s->n, s->n += 8; v = s->bits & ((1u << n) - 1); s->bits >>= n; s->n -= n; return v; }
struct code { uint16_t count[16], sym[288]; };
static void build(struct code *h, const uint8_t *l, int n)
{
	uint16_t o[16]; int i; memset(h->count, 0, sizeof h->count); for (i = 0; i < n; i++) h->count[l[i]]++; h->count[0] = 0;
	for (o[1] = 0, i = 1; i < 15; i++) o[i + 1] = o[i] + h->count[i]; for (i = 0; i < n; i++) if (l[i]) h->sym[o[l[i]]++] = i;
}
static int symbol(struct in *s, const struct code *h)
{ int c = 0, first = 0, at = 0, i; for (i = 1; i < 16; i++) { c |= bits(s, 1); if (c - h->count[i] < first) return h->sym[at + c - first]; at += h->count[i]; first = (first + h->count[i]) << 1; c <<= 1; } return -1; }
static bool unpack(struct in *s, uint8_t *out, uint32_t room)	/* true when it fills the room exactly */
{
	static const uint16_t lb[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, db[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
	static const uint8_t le[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 }, de[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 }, order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
	struct code lit, dis; uint8_t l[320]; uint32_t n = 0, last; int i, k, x, r;
	do {
		last = bits(s, 1); k = bits(s, 2);
		if (k == 0) { s->bits = 0; s->n = 0; r = byte_(s); r |= byte_(s) << 8; byte_(s); byte_(s); if (s->end || n + r > room) return false; copy(s, out + n, r); n += r; continue; }
		if (k == 3) return false;
		if (k == 1) { for (i = 0; i < 288; i++) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; build(&lit, l, 288); memset(l, 5, 30); build(&dis, l, 30); }
		else {
			int nl = bits(s, 5) + 257, nd = bits(s, 5) + 1, nc = bits(s, 4) + 4; if (nl > 286 || nd > 30) return false; memset(l, 0, 19); for (i = 0; i < nc; i++) l[order[i]] = bits(s, 3); build(&lit, l, 19);
			for (i = 0; i < nl + nd; ) { x = symbol(s, &lit); if (x < 0 || s->end) return false; if (x < 16) { l[i++] = x; continue; } r = x == 16 ? (i ? l[i - 1] : 255) : 0; if (r == 255) return false; k = x == 16 ? 3 + bits(s, 2) : x == 17 ? 3 + bits(s, 3) : 11 + bits(s, 7); if (i + k > nl + nd) return false; while (k--) l[i++] = r; }
			build(&dis, l + nl, nd); { uint8_t t[288]; memcpy(t, l, nl); build(&lit, t, nl); }
		}
		for (;;) {
			x = symbol(s, &lit); if (x < 0 || s->end) return false; if (x == 256) break; if (x < 256) { if (n == room) return false; out[n++] = x; continue; }
			x -= 257; if (x > 28) return false; r = lb[x] + bits(s, le[x]); x = symbol(s, &dis); if (x < 0 || x > 29) return false; k = db[x] + bits(s, de[x]); if ((uint32_t)k > n || n + r > room) return false; for (; r--; n++) out[n] = out[n - k];
		}
	} while (!last);
	return n == room;
}
/* ---- writing ---- */
static void put(uint32_t off, const uint8_t *d)	/* one sector, when it is different */
{
	uint32_t irq; if (!memcmp(FLASH(off), d, 4096)) return;
	irq = save_and_disable_interrupts(); flash_range_erase(off, 4096); flash_range_program(off, d, 4096); restore_interrupts(irq);
}
typedef void erase_(uint32_t, size_t); typedef void program_(uint32_t, const uint8_t *, size_t);
static inline __attribute__((always_inline)) bool same(const uint8_t *d, uint32_t o)
{
	const uint32_t *a = (const uint32_t *)(XIP_BASE + o), *b = (const uint32_t *)(d + o); uint32_t i;
	for (i = 0; i < 1024; i++) if (a[i] != b[i]) return false;
	return true;
}
/* The boot stage. Its first sector, by which the chip knows it, goes first and comes back last: half a boot stage must never start.
 * This runs from a copy of itself in RAM, so it calls nothing by name; it has no place of its own there, since every byte of core 1 is taken. */
static void __attribute__((noreturn, noinline, noclone)) last(const uint8_t *d, erase_ *erase, program_ *program)
{
	uint32_t o; bool all = true;
	(void)save_and_disable_interrupts();
	for (o = 0; o < SELF; o += 4096) all &= same(d, o);
	if (!all) {
		erase(0, 4096);
		for (o = 4096; o < SELF; o += 4096) while (!same(d, o)) erase(o, 4096), program(o, d + o, 4096);
		while (!same(d, 0)) erase(0, 4096), program(0, d, 4096);
	}
	erase(STAGE, sizeof(struct stage));
	*(volatile uint32_t *)WD_SCRATCH = WD_CLEAN;
	psm_hw->wdsel = PSM_WDSEL_BITS & ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS);
	watchdog_hw->ctrl = WATCHDOG_CTRL_TRIGGER_BITS;
	for (;;) ;
}
#define COPY (SRAM_BASE + 0x72000)
static bool right(struct head *h)	/* nothing is written before this is true */
{
	struct in s; uint32_t c = ~0u, n; uint8_t *const b = ROOM; if (rec->n > PIECES || crc32(~0u, (const uint8_t *)&rec->n, 16 + rec->n * 4) != rec->crc) return false;
	seek(&s, 0); for (n = rec->len; n && !s.end; ) { uint32_t k = MIN(MIN(s.left, n), 4095u); if (k) c = crc32(c, s.p, k), s.left -= k, s.p += k, n -= k; if (!s.left && n) next_piece(&s); }
	if (n || c != rec->file) return false; seek(&s, 0); copy(&s, h, sizeof *h); bool all = !memcmp(h->magic, "PICOUP01", 8); if ((!all && memcmp(h->magic, "PICODL01", 8)) || h->blocks > 64) return false; if (all && ( h->blocks * BLOCK < SELF || h->len != h->blocks * BLOCK || h->len > 0x200000)) return false; if (h->len > 0x200000 || h->len < SELF || h->len % 4096) return false;
	for (c = ~0u, n = 0; n < h->blocks; n++) { uint32_t at = sizeof *h + 4 * h->blocks, l, i; seek(&s, sizeof *h); for (i = 0; i < n; i++) copy(&s, &l, 4), at += l; seek(&s, at); if (!unpack(&s, b, BLOCK)) return false; c = crc32(c, b, BLOCK); }
	return !all || ~c == h->crc;	/* the sum of a small one is that of the image it makes, and is looked at when that is there */
}
/* ---- a small update, on the spot ----
 * Every step makes one sector out of what lies in flash and what the file has. The new content goes to JOURNAL first and then to its
 * place. So whenever the power goes, the next start finds out where it was, without any notes: a sector that has its sum is done; when
 * JOURNAL has that sum, it only has to be copied; and else what the step reads is still there as it was. */
#define OPS ((uint8_t *)SRAM_BASE)	/* a block of the file; the stack is above, just below ROOM */
#define SECTOR (OPS + BLOCK)
struct ops { uint32_t n, at, pos, blocks; bool end; };
static void more(struct ops *o)
{
	struct in s; uint32_t l; if (o->n >= o->blocks) { o->end = true; o->pos = 0; return; }
	seek(&s, sizeof(struct head) + 4 * o->n++); copy(&s, &l, 4); seek(&s, o->at); o->at += l; if (!unpack(&s, OPS, BLOCK)) o->end = true; o->pos = 0;
}
static uint32_t op(struct ops *o) { if (o->pos == BLOCK) more(o); return OPS[o->pos++]; }
static uint32_t op2(struct ops *o) { uint32_t v = op(o); return v | op(o) << 8; }
static uint32_t op4(struct ops *o) { uint32_t v = op2(o); return v | op2(o) << 16; }
static uint32_t sum(const uint8_t *p, uint32_t n) { return ~crc32(~0u, p, n); }
static bool write_(uint32_t off, const uint8_t *d) { for (int i = 0; i < 3; i++) { put(off, d); if (!memcmp(FLASH(off), d, 4096)) return true; } return false; }
static bool small(const struct head *h)	/* false: nothing was changed. The new boot stage is in ROOM then */
{
	struct ops o = { 0, sizeof *h + 4 * h->blocks, BLOCK, h->blocks, false }; bool begun = false; uint32_t s, want, n, k, from, i;
	memcpy(ROOM, FLASH(0), SELF);
	while ((s = op2(&o)) != 0xffff) {
		want = op4(&o); if (o.end || s >= 512 || (s >= STAGE / 4096 && s <= JOURNAL / 4096)) goto bad;
		for (n = 0; n < 4096; ) {
			k = op2(&o); from = op4(&o); if (o.end || n + k > 4096 || from > 0x200000 - k) goto bad; for (i = 0; i < k; i++) SECTOR[n++] = FLASH(from)[i] + op(&o);
			k = op2(&o); if (o.end || n + k > 4096) goto bad; for (i = 0; i < k; i++) SECTOR[n++] = op(&o);
		}
		bool good = sum(SECTOR, 4096) == want;
		if (s < SELF / 4096) { if (!good) goto bad; memcpy(ROOM + s * 4096, SECTOR, 4096); continue; }
		if (sum(FLASH(s * 4096), 4096) == want) { begun = true; continue; }
		if (sum(FLASH(JOURNAL), 4096) == want) memcpy(SECTOR, FLASH(JOURNAL), 4096); else if (!good) goto bad;
		begun = true; if (!write_(JOURNAL, SECTOR) || !write_(s * 4096, SECTOR)) goto bad;
	}
	memset(SECTOR, 0xff, 4096); if (!write_(JOURNAL, SECTOR)) goto bad;
	for (want = crc32(~0u, ROOM, SELF), i = SELF; i < h->len; i += 4096) want = crc32(want, i >= STAGE && i < STAGE + sizeof(struct stage) ? SECTOR : FLASH(i), 4096);	/* the record lies where the image has 0xff */
	if (~want == h->crc) return true;
bad:	if (begun) reset_usb_boot(0, 0);	/* half a system must not start: the chip shows its USB drive, and /data is still there */
	return false;
}
void renew(void)
{
	struct head h; struct in s; uint32_t n, i, at, l; bool part; if (rec->magic != STAGE_MAGIC) return;
	if (!right(&h) || ((part = h.magic[4] == 'D') && !small(&h))) { uint32_t irq = save_and_disable_interrupts(); flash_range_erase(STAGE, sizeof(struct stage)); restore_interrupts(irq); return; }
	if (part) goto boot;
	for (at = sizeof h + 4 * h.blocks, n = 0; n < h.blocks; n++, at += l) {
		seek(&s, sizeof h + 4 * n); copy(&s, &l, 4); if (n * BLOCK < SELF) continue;
		seek(&s, at); unpack(&s, ROOM, BLOCK);
		for (i = 0; i < BLOCK; i += 4096) if (n * BLOCK + i < STAGE || n * BLOCK + i >= STAGE + sizeof(struct stage)) put(n * BLOCK + i, ROOM + i);
	}
	for (at = sizeof h + 4 * h.blocks, n = 0; n * BLOCK < SELF; n++, at += l) { seek(&s, sizeof h + 4 * n); copy(&s, &l, 4); seek(&s, at); unpack(&s, ROOM + n * BLOCK, BLOCK); }
boot:	memcpy((void *)COPY, (const void *)((uintptr_t)last & ~1u), 1024); __dsb(); __isb();
	((void (*)(const uint8_t *, erase_ *, program_ *))(COPY | 1))(ROOM, flash_range_erase, flash_range_program);
}
