/* cyw43_arch_poll.c starts BTstack here, a Bluetooth library that PicoLinux does not use: the protocol lives in a program under Linux, see bt.c. */
#include "pico/async_context.h"
static inline bool btstack_cyw43_init(async_context_t *c) { return true; }
static inline void btstack_cyw43_deinit(async_context_t *c) { }
