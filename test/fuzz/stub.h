/* What the files of boot/ want from pico-sdk, as far as they need it on a PC. run.sh puts this in the place of its headers. */
#ifndef STUB_H
#define STUB_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#define XIP_BASE 0x10000000u
#define SRAM_BASE 0x20000000u
#define count_of(a) (sizeof(a) / sizeof(*(a)))
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#define MAX(a, b) ((a) > (b) ? (a) : (b))
static inline void __dmb(void) { } static inline void __dsb(void) { } static inline void __isb(void) { }
static inline uint32_t save_and_disable_interrupts(void) { return 0; } static inline void restore_interrupts(uint32_t i) { }
void flash_range_erase(uint32_t o, size_t n); void flash_range_program(uint32_t o, const uint8_t *d, size_t n);
extern struct stubs { uint32_t ctrl, wdsel, cs, div, fifo; } stubs;
#define watchdog_hw (&stubs)
#define psm_hw (&stubs)
#define adc_hw (&stubs)
#define PSM_WDSEL_BITS 0
#define PSM_WDSEL_ROSC_BITS 0
#define PSM_WDSEL_XOSC_BITS 0
#define WATCHDOG_CTRL_TRIGGER_BITS 0
/* net.c */
typedef uint64_t absolute_time_t; extern uint64_t clock_us;
static inline uint32_t time_us_32(void) { return ++clock_us; } static inline absolute_time_t get_absolute_time(void) { return clock_us; } static inline uint32_t to_ms_since_boot(absolute_time_t t) { return t / 1000; } static inline uint64_t time_us_64(void) { return clock_us; }
static inline void tight_loop_contents(void) { clock_us += 100; } void busy_wait_us(uint32_t n); static inline void watchdog_update(void) { }
uint32_t get_rand_32(void);
enum { CYW43_LINK_BADAUTH = -3, CYW43_LINK_NONET, CYW43_LINK_FAIL, CYW43_LINK_DOWN, CYW43_LINK_JOIN, CYW43_LINK_NOIP, CYW43_LINK_UP };
#define CYW43_COUNTRY(a, b, c) ((a) | (b) << 8)
#define CYW43_COUNTRY_WORLDWIDE 0
#define ADC_CS_EN_BITS 1
#define ADC_CS_TS_EN_BITS 2
#define DMA_SIZE_16 1
#define DREQ_ADC 1
#define CORE1_RAM 0x20077000
typedef int dma_channel_config;
static inline void hw_set_bits(uint32_t *a, uint32_t b) { *a |= b; } static inline void adc_run(bool b) { } static inline void adc_fifo_drain(void) { } static inline void adc_select_input(uint32_t i) { } static inline void adc_fifo_setup(bool a, bool b, int c, bool d, bool e) { }
static inline void dma_channel_abort(int c) { } static inline dma_channel_config dma_channel_get_default_config(int c) { return 0; } static inline bool dma_channel_is_busy(int c) { return false; } static inline void dma_channel_configure(int c, dma_channel_config *f, void *to, uint32_t *from, int n, bool go) { }
#define channel_config_set_transfer_data_size(c, s)
#define channel_config_set_read_increment(c, s)
#define channel_config_set_write_increment(c, s)
#define channel_config_set_dreq(c, s)
#endif
