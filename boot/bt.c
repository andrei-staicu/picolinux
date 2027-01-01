/* Bluetooth on the CYW43439. The chip keeps two rings of 4 KB in its own memory, one for each direction, and four indexes; the host reads and
 * writes them over the same wires as Wi-Fi. This is the part of the SDK's cybt_shared_bus that is needed here, without memory from a heap and
 * without stopping the board when something is odd. Its constants come from there. */
#include <string.h>
#include "pico/stdlib.h"
#include "pico/cyw43_driver.h"
#include "cyw43.h"
#include "cyw43_ll.h"
#include "cyw43_btbus.h"
#include "cyw43_btfw_43439.h"
#include "bt.h"
bool flash_turn(void);

#define CODE 0x19000000u		/* where its firmware goes */
#define POWER (CODE + 0x640894u)
#define CHIP 0x18000c7cu		/* what it says: bit 24 ready, bit 8 awake */
#define HOST 0x18000d6cu		/* what we say: bit 24 ready, bit 17 wake up, bit 1 changes with every packet */
#define BASE 0x18000d68u
#define RING 4096u
enum { TO_IN, TO_OUT, FROM_IN, FROM_OUT };
static uint32_t base, said;
#define LL (&cyw43_state.cyw43_ll)
static uint32_t rd(uint32_t a) { return cyw43_ll_read_backplane_reg(LL, a); }
static void wr(uint32_t a, uint32_t v) { cyw43_ll_write_backplane_reg(LL, a, v); }
static void say(uint32_t v) { said = v; wr(HOST, v); }
static void pause(void) { uint32_t t = time_us_32(); while (time_us_32() - t < 1000) flash_turn(); }	/* Linux may be waiting for its flash */
static bool until(uint32_t bit) { for (int i = 0; i < 300; i++) { if (rd(CHIP) & bit) return true; pause(); } return false; }
/* 64 bytes at a time, never across a boundary of 4 KB */
static uint32_t piece(uint32_t a, uint32_t n) { n = MIN(n, 64u); return MIN(n, 4096 - (a & 4095)); }
static void copy(uint32_t a, uint8_t *b, uint32_t n, bool out)
{ for (uint32_t k; n; a += k, b += k, n -= k) { k = piece(a, n); if (out) cyw43_ll_write_backplane_mem(LL, a, k, b); else cyw43_ll_read_backplane_mem(LL, a, k, b); } }

int cyw43_btbus_init(cyw43_ll_t *self)	/* called by the driver, once for every time the chip is switched on */
{
	const uint8_t *f = cyw43_btfw_43439; uint32_t high = 0, w[16]; uint8_t *b = (uint8_t *)w;
	f += f[0] + 2;			/* its version, and the number of records */
	wr(POWER, 3);
	for (;;) {			/* records: length, address, kind */
		uint32_t n = f[0], a = f[1] << 8 | f[2], kind = f[3], k, pad; f += 4;
		if (!n) break;
		if (kind == 4) high = f[0] << 24 | f[1] << 16; else if (kind == 2) high = (f[0] << 8 | f[1]) << 4; else if (kind == 5) high = f[0] << 24 | f[1] << 16 | f[2] << 8 | f[3];
		else if (!kind) for (a += high + CODE; n; a += k, f += k, n -= k) {	/* whole words: what is around it stays */
			pad = a & 3; k = MIN(n, piece(a & ~3u, 64) - pad); uint32_t all = (pad + k + 3) & ~3u;
			if (pad) w[0] = rd(a & ~3u);
			if ((pad + k) & 3) { uint32_t last = rd((a & ~3u) + all - 4); if (all > 4 || !pad) w[all / 4 - 1] = last; }
			memcpy(b + pad, f, k); cyw43_ll_write_backplane_mem(LL, a & ~3u, all, b); flash_turn();
		}
		f += n;
	}
	for (int i = 0; i < 150; i++) pause();
	if (!until(1u << 24)) return -1;
	base = rd(BASE); memset(w, 0, 16); copy(base + 2 * RING, b, 16, true);
	if (!until(1u << 8)) return -1;
	say(1u << 24 | 1u << 17); say(said ^ 2); return 0;
}
int cyw43_btbus_read(uint8_t *b, uint32_t max, uint32_t *n) { return -1; }	/* the driver has functions around these, which nobody calls */
int cyw43_btbus_write(uint8_t *b, uint32_t n) { return -1; }
void cyw43_bluetooth_hci_process(void) { }	/* bt_get looks by itself */

bool bt_on(void) { return !cyw43_bluetooth_hci_init(); }
bool bt_lost(void) { return !cyw43_state.bt_loaded; }
static bool where(uint32_t *x) { copy(base + 2 * RING, (uint8_t *)x, 16, false); return (x[0] | x[1] | x[2] | x[3]) < RING; }
static void ring(uint32_t at, uint8_t *b, uint32_t n, bool out)	/* at: in the two rings */
{ uint32_t r = at & RING, o = at & (RING - 1), a = MIN(n, RING - o); copy(base + r + o, b, a, out); if (n > a) copy(base + r, b + a, n - a, out); }
void bt_skip(void) { uint32_t x[4]; if (where(x) && x[FROM_IN] != x[FROM_OUT]) wr(base + 2 * RING + 4 * FROM_OUT, x[FROM_IN]), say(said ^ 2); }
int bt_get(uint8_t *b, uint32_t room)
{
	uint32_t x[4], there, n;
	if (!where(x) || (there = (x[FROM_IN] - x[FROM_OUT]) & (RING - 1)) < 4) return 0;
	ring(RING + x[FROM_OUT], b, 4, false); n = b[0] | b[1] << 8 | b[2] << 16;
	if (n > RING || ((n + 7) & ~3u) > there) return 0;	/* not all of it yet */
	if (n <= BT_MAX) { if (n + 4 > room) return 0; ring(RING + ((x[FROM_OUT] + 4) & (RING - 1)), b + 4, (n + 3) & ~3u, false); }
	wr(base + 2 * RING + 4 * FROM_OUT, (x[FROM_OUT] + ((n + 7) & ~3u)) & (RING - 1)); say(said ^ 2);
	return n <= BT_MAX ? (int)n : 0;	/* a longer one is for the classic kind of Bluetooth and is lost */
}
bool bt_put(uint8_t *b, uint32_t n)
{
	uint32_t x[4], all = (n + 7) & ~3u;
	if (!where(x) || ((x[TO_OUT] - x[TO_IN] - 4) & (RING - 1)) < all) return false;
	b[0] = n; b[1] = n >> 8; b[2] = 0;
	ring(x[TO_IN], b, all, true); wr(base + 2 * RING + 4 * TO_IN, (x[TO_IN] + all) & (RING - 1)); say(said ^ 2); return true;
}
