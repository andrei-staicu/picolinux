/*
 * PicoLinux boot stage. Core 0 starts Linux in place from flash; core 1 stays
 * here for good: USB console, Wi-Fi, SSH and flash writes.
 */
#include <string.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "pico/stdio_usb.h"
#include "pico/stdio/driver.h"
#include "pico/bootrom.h"
#include "hardware/flash.h"
#include "hardware/structs/io_qspi.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "hardware/structs/nvic.h"
#include "hardware/structs/mpu.h"
#include "hardware/structs/systick.h"
#include "hardware/structs/sio.h"
#include "shm.h"
#include "net.h"
#include "update.h"

#define KERNEL	0x10080000u
#define DTB	0x1007f000u
#define mbx	((struct shm *)SHM_ADDR)
#define usb	(&mbx->port[0])
#define BACKLOG	2048u
_Static_assert(sizeof(struct shm) <= 4096, "mailbox must fit SCRATCH_X");

#define core1_stack ((uint32_t *)SRAM_SCRATCH_Y_BASE)	/* all 4 KB */
static char backlog[BACKLOG];
static uint32_t bl_w, bl_r;

/* Linux sits here, in RAM and with interrupts off, while flash cannot be executed. */
static void __no_inline_not_in_flash_func(park)(void)
{
	mbx->parked = 1;
	while (mbx->cmd != CMD_NONE)
		if (mbx->cmd == CMD_HALT)
			__wfi();
	mbx->parked = 0;
	__dsb(); __isb();
}

/* BOOTSEL pulls down the chip select of the flash: let go of that wire for a moment and look. */
static int __no_inline_not_in_flash_func(button)(void)
{
	uint32_t irq = save_and_disable_interrupts();
	int down;

	hw_write_masked(&io_qspi_hw->io[1].ctrl, GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB, IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
	for (volatile int i = 0; i < 1000; i++) ;	/* the pull-up needs time */
	down = !(sio_hw->gpio_hi_in & SIO_GPIO_HI_IN_QSPI_CSN_BITS);
	hw_write_masked(&io_qspi_hw->io[1].ctrl, GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB, IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
	restore_interrupts(irq);
	return down;
}

static int flash_job(uint32_t cmd)
{
	static uint8_t page[FLASH_PAGE_SIZE];
	uint32_t off = mbx->a0, irq, i, base = off & ~(FLASH_PAGE_SIZE - 1);

	if ((off < 0x200000u || off >= 0x3f0000u) && (off < STAGE || off >= STAGE + sizeof(struct stage)))
		return -22;		/* never touch the system itself */
	while (!mbx->parked) tight_loop_contents();
	bool whole = cmd == CMD_PROG && mbx->a2 > FLASH_PAGE_SIZE;	/* pages of Linux, up to 4 KB, as they are */
	if (whole && (off != base || mbx->a2 > FLASH_SECTOR_SIZE || mbx->a2 % FLASH_PAGE_SIZE || mbx->a1 < SRAM_BASE)) return -22;
	if (cmd == CMD_PROG && !whole) {
		memset(page, 0xff, sizeof page);
		memcpy(page + off - base, (void *)mbx->a1, mbx->a2);
	}
	uint32_t len = mbx->a1 == FLASH_BLOCK_SIZE && !(off & (FLASH_BLOCK_SIZE - 1)) && off >= 0x200000u ? FLASH_BLOCK_SIZE : FLASH_SECTOR_SIZE;
	irq = save_and_disable_interrupts();
	if (cmd == CMD_ERASE)
		flash_range_erase(off, len);
	else
		flash_range_program(base, whole ? (const uint8_t *)mbx->a1 : page, whole ? mbx->a2 : FLASH_PAGE_SIZE);
	restore_interrupts(irq);
	if (cmd == CMD_ERASE) {
		for (i = 0; i < len; i += 4)
			if (*(uint32_t *)(XIP_BASE + off + i) != ~0u)
				return -5;
		return 0;
	}
	return memcmp((void *)(XIP_BASE + off), whole ? (const uint8_t *)mbx->a1 : page + off - base, mbx->a2) ? -5 : 0;
}

static void output(void);
static void command(uint32_t cmd)
{
	int ret = -22;

	if (cmd == CMD_REBOOT || cmd == CMD_BOOTSEL || cmd == CMD_HALT)	/* the last words go out, then the network hangs up */
		for (int i = 0; i < 300; i++) {
			if (i == 100)
				net_hangup(cmd == CMD_HALT ? "powering off" : "restarting");
			output();
			net_poll();
			sleep_ms(1);
		}
	if (cmd == CMD_HALT) {
		static const char msg[] = "The board is off. Its BOOTSEL button turns it on again.\r\n";

		while (!mbx->parked) tight_loop_contents();
		net_off();
		hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
		if (stdio_usb_connected())
			stdio_usb.out_chars(msg, sizeof msg - 1);
		for (int seen = 0; !seen || button(); seen |= button())	/* pressed, then let go */
			sleep_ms(50);
		cmd = CMD_REBOOT;
	}
	if (cmd == CMD_REBOOT) {
		if (watchdog_hw->scratch[0] != WD_PANIC && watchdog_hw->scratch[0] != WD_FAULT)
			watchdog_hw->scratch[0] = WD_CLEAN;
		watchdog_reboot(0, 0, 10);
		while (true) tight_loop_contents();
	}
	if (cmd == CMD_BOOTSEL) {
		watchdog_hw->scratch[0] = WD_CLEAN;
		reset_usb_boot(0, 0);
	}
	if (cmd == CMD_REQ)
		ret = net_request(mbx->req, mbx->reply, sizeof mbx->reply);
	if (cmd == CMD_ERASE || cmd == CMD_PROG)
		ret = flash_job(cmd);
	if (cmd == CMD_BUTTON) {
		while (!mbx->parked) tight_loop_contents();
		ret = button();
	}
	mbx->cmd_ret = ret;
	__dmb();
	mbx->cmd = CMD_NONE;
}

bool flash_turn(void) { uint32_t c = mbx->cmd; if (c != CMD_ERASE && c != CMD_PROG) return false; command(c); return true; }
void net_bell(void) { sio_hw->doorbell_out_set = 1; }

/* Until a terminal opens the port, keep only the newest output. */
static void output(void)
{
	bool up = stdio_usb_connected();
	uint32_t r = usb->out_r, n = usb->out_w - r;

	if (up != mbx->attached) {		/* init starts or ends the USB shell */
		mbx->attached = up;
		__dmb();
		mbx->wake = 1;
		net_bell();
	}
	if (up && bl_w != bl_r) {
		if (bl_w - bl_r > BACKLOG) {
			bl_r = bl_w - BACKLOG;
			while (bl_r != bl_w && backlog[bl_r++ % BACKLOG] != '\n') ;
		}
		while (bl_r != bl_w) {
			uint32_t o = bl_r % BACKLOG, l = MIN(MIN(bl_w - bl_r, BACKLOG - o), 64u);
			stdio_usb.out_chars(backlog + o, l);
			bl_r += l;
		}
	}
	if (!n)
		return;
	__dmb();
	n = MIN(MIN(n, usb->osz - r % usb->osz), 64u);
	if (up)
		stdio_usb.out_chars((char *)usb->out + r % usb->osz, n);
	else
		for (uint32_t i = 0; i < n; i++)
			backlog[bl_w++ % BACKLOG] = usb->out[(r + i) % usb->osz];
	__dmb();
	usb->out_r = r + n;
	__dmb();
	if (usb->stall)
		net_bell();
}

static void input(void)
{
	uint32_t w = usb->in_w, room = usb->isz - (w - usb->in_r);
	char b[64];
	int n;

	if (!room)
		return;
	n = stdio_usb.in_chars(b, MIN(room, sizeof b));
	if (n <= 0)
		return;
	for (int i = 0; i < n; i++)
		usb->in[(w + i) % usb->isz] = b[i];
	__dmb();
	usb->in_w = w + n;
	__dmb();
	net_bell();
}

/* Restarts the board when either core stops: armed by Linux's first answer. */
static void guard(void)
{
	static uint32_t last;
	uint32_t now = time_us_32();

	if ((mbx->ping > 1 && now - last < 1000000) || mbx->pong != mbx->ping)
		return;
	last = now;
	if (mbx->ping == 1) {
		watchdog_hw->scratch[0] = WD_ARMED;	/* without this word it was not us who used the watchdog, but the boot ROM, after a new image */
		watchdog_enable(8000, true);
	}
	else
		watchdog_update();
	mbx->ping++;
	net_bell();
}

/*
 * Core 1 sleeps until something happens. Linux rings the doorbell; USB and the radio
 * interrupt by themselves; the tick covers the network timers. Any of them that comes
 * while the loop is working sets `awake`, so nothing is missed.
 */
#ifdef NETSIM
#define TICK_US	500		/* the simulated network does not interrupt */
#else
#define TICK_US	5000
#endif
static volatile bool awake;
static void bell_irq(void) { *(volatile uint32_t *)DOORBELL_IN_CLR = 0xff; awake = true; }
static void tick_irq(void) { timer_hw->intr = 2; timer_hw->alarm[1] = timer_hw->timerawl + TICK_US; awake = true; }

static uint32_t moved(void)
{
	uint32_t n = 0;

	for (int i = 0; i < NPORT; i++)
		n += mbx->port[i].out_r + mbx->port[i].in_w;
	return n;
}

static void rest(void)
{
	uint32_t irq = save_and_disable_interrupts();

	if (!awake)
		__wfi();	/* also returns for interrupts that are waiting to be let in */
	restore_interrupts(irq);
}

static void core1_main(void)
{
	/* Timer interrupts must live here: core 0 belongs to Linux. */
	alarm_pool_init_default();
	stdio_usb_init();
	hardware_alarm_claim(1);
	irq_set_exclusive_handler(TIMER0_IRQ_1, tick_irq);
	irq_set_exclusive_handler(SIO_IRQ_BELL, bell_irq);
	irq_set_enabled(TIMER0_IRQ_1, true);
	irq_set_enabled(SIO_IRQ_BELL, true);
	hw_set_bits(&timer_hw->inte, 2);
	timer_hw->alarm[1] = timer_hw->timerawl + TICK_US;
	while (true) {
		uint32_t before = moved();

		awake = false;
		__dmb();
		output();
		input();
		net_poll();
		guard();
		if (mbx->cmd != CMD_NONE)
			command(mbx->cmd);
		if (before == moved())	/* else there may be more to do right away */
			rest();
	}
}

static void __attribute__((noreturn, naked)) enter(uint32_t dtb, uint32_t pc)
{
	pico_default_asm_volatile(
		"mov r2, r0\n"		/* r2 = device tree */
		"mov r4, r1\n"
		"movs r0, #0\n"
		"msr msplim, r0\n"
		"msr psplim, r0\n"
		"msr control, r0\n"	/* privileged, MSP, no FP context */
		"isb\n"
		"mvns r1, r0\n"		/* r1 = ~0: device tree boot */
		"bx r4\n");
}

static void __attribute__((noreturn, noinline, used)) start(void)
{
	renew();
	memset(mbx, 0, sizeof *mbx);
	usb->out = mbx->out0; usb->osz = sizeof mbx->out0;
	usb->in = mbx->in0; usb->isz = sizeof mbx->in0;
	usb->open = 1;
	mbx->park = park;
	mbx->magic = SHM_MAGIC;
	multicore_launch_core1_with_stack(core1_main, core1_stack, 4096);

	/* Hand core 0 over in a clean state. */
	__asm volatile("cpsid i");
	systick_hw->csr = 0;
	mpu_hw->ctrl = 0;
	for (int i = 0; i < 2; i++) {
		nvic_hw->icer[i] = ~0u;
		nvic_hw->icpr[i] = ~0u;
	}
	for (int i = 0; i < 16; i++)
		nvic_hw->ipr[i] = 0;	/* the SDK gives all 0x80, as low as a system call in Linux: no interrupt would get through */
	enter(DTB, KERNEL | 1);
}

int main(void)
{
	/* Core 1 inherits this core's boot stack, so move into RAM Linux will reuse. */
	pico_default_asm_volatile("movs r0, #0\n msr msplim, r0\n msr msp, %0\n b start\n" : : "r" (SRAM_BASE + 0x10000) : "r0");
	__builtin_unreachable();
}
