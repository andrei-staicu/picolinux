/* The Bluetooth half of the radio chip: packets in and out, nothing about what is in them. */
#include <stdbool.h>
#include <stdint.h>
#define BT_MAX 504u		/* the longest packet that is carried, without its head */
bool bt_on(void);			/* loads its firmware if need be; 0.3 s */
bool bt_lost(void);			/* the chip was switched off meanwhile */
void bt_skip(void);			/* forgets what came so far */
int bt_get(uint8_t *b, uint32_t room);		/* b: 4 + BT_MAX bytes, 4 aligned: u16 length, 0, kind, packet. 0: nothing, or longer than room */
bool bt_put(uint8_t *b, uint32_t n);		/* the same, with n bytes behind the head; false: no room yet */
