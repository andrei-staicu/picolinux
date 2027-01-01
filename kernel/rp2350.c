// SPDX-License-Identifier: GPL-2.0
/*
 * Raspberry Pi RP2350 support for PicoLinux: TIMER1 clocksource/clockevent,
 * consoles over the core-1 USB/SSH bridge, flash storage, control device, restart.
 */
#include <linux/clockchips.h>
#include <linux/clocksource.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_irq.h>
#include <linux/reboot.h>
#include <linux/sched_clock.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/mtd/mtd.h>
#include <linux/sched/signal.h>
#include <linux/slab.h>
#include <linux/panic.h>
#include <linux/panic_notifier.h>
#include <asm/thread_notify.h>
#include <asm/system_info.h>
#include <linux/console.h>
#include <linux/timer.h>
#include <linux/mm.h>
#include <linux/cred.h>
#include <linux/tty.h>
#include <linux/tty_driver.h>
#include <linux/tty_flip.h>
#include "shm.h"
#include "../tty/tty.h"

/* ---- TIMER1: 64-bit, 1 MHz ---- */
#define T_ALARM0	0x10
#define T_ARMED		0x20
#define T_RAWL		0x28
#define T_INTR		0x3c
#define T_INTE		0x40

static void __iomem *tb;

static u64 notrace rp2350_sched_clock(void)
{
	return readl_relaxed(tb + T_RAWL);
}

static int rp2350_next_event(unsigned long delta, struct clock_event_device *ce)
{
	u32 target = readl_relaxed(tb + T_RAWL) + delta;

	writel_relaxed(target, tb + T_ALARM0);
	/* The alarm matches on equality: report a target already missed. */
	if ((s32)(target - readl_relaxed(tb + T_RAWL)) <= 0 &&
	    (readl_relaxed(tb + T_ARMED) & 1)) {
		writel_relaxed(1, tb + T_ARMED);
		return -ETIME;
	}
	return 0;
}

static int rp2350_timer_shutdown(struct clock_event_device *ce)
{
	writel_relaxed(1, tb + T_ARMED);
	return 0;
}

static struct clock_event_device rp2350_ce = {
	.name			= "rp2350-timer",
	.features		= CLOCK_EVT_FEAT_ONESHOT,
	.rating			= 300,
	.set_next_event		= rp2350_next_event,
	.set_state_shutdown	= rp2350_timer_shutdown,
	.set_state_oneshot	= rp2350_timer_shutdown,
};

static irqreturn_t rp2350_timer_irq(int irq, void *dev)
{
	writel_relaxed(1, tb + T_INTR);
	rp2350_ce.event_handler(&rp2350_ce);
	return IRQ_HANDLED;
}

static int __init rp2350_timer_init(struct device_node *np)
{
	int irq = irq_of_parse_and_map(np, 0);

	tb = of_iomap(np, 0);
	if (!tb || !irq)
		return -EINVAL;
	writel_relaxed(1, tb + T_ARMED);
	writel_relaxed(1, tb + T_INTR);
	writel_relaxed(1, tb + T_INTE);
	sched_clock_register(rp2350_sched_clock, 32, 1000000);
	clocksource_mmio_init(tb + T_RAWL, "rp2350-timer", 1000000, 300, 32,
			      clocksource_mmio_readl_up);
	if (request_irq(irq, rp2350_timer_irq, IRQF_TIMER, "timer", NULL))
		return -EBUSY;
	rp2350_ce.cpumask = cpumask_of(0);
	clockevents_config_and_register(&rp2350_ce, 1000000, 8, 0x7fffffff);
	return 0;
}
TIMER_OF_DECLARE(rp2350, "raspberrypi,rp2350-timer", rp2350_timer_init);

/* ---- terminals over the mailbox: hvc0 is USB, hvc1.. are SSH sessions ---- */
#define SHM		((struct shm *)SHM_ADDR)
static void ring(void)
{
	mb();
	RING_CORE1();
}

static struct tty_driver *term_drv;
static struct tty_port term_port[NPORT];
static u16 term_owner[NPORT];	/* the user who has made a call there */

/* Interrupts off: the memory of the ring may go back to Linux in one. */
static unsigned int ring_put(struct port *p, const u8 *b, unsigned int n)
{
	u32 w, i;
	unsigned long flags;

	local_irq_save(flags);
	if (!p->open) {
		local_irq_restore(flags);
		return n;	/* nobody there any more */
	}
	w = p->out_w;
	n = min(n, p->osz - (w - p->out_r));
	for (i = 0; i < n; i++)
		p->out[(w + i) & (p->osz - 1)] = b[i];
	mb();
	p->out_w = w + n;
	local_irq_restore(flags);
	if (n)
		ring();
	return n;
}

/* Interrupts off. Core 1 borrows a page for every connection and gives it back. */
static void lend(int i)
{
	struct sess *e = &SHM->sess[i];
	struct port *p = &SHM->port[1 + i];

	if (e->lend == LEND_BACK || e->lend == LEND_WANT)
		term_owner[1 + i] = 0;	/* who made the last call here has no business with the next one */
	if (e->lend == LEND_BACK) {
		if (p->used)
			tty_port_tty_hangup(&term_port[1 + i], false);
		free_page((unsigned long)e->mem);
		e->mem = NULL;
		mb();
		e->lend = LEND_NONE;
	} else if (e->lend == LEND_WANT) {
		p->in_r = p->in_w = p->out_r = p->out_w = 0;
		if (global_zone_page_state(NR_FREE_PAGES) + global_node_page_state(NR_ACTIVE_FILE) + global_node_page_state(NR_INACTIVE_FILE) > LEND_KEEP)	/* copies of files make room */
			e->mem = (void *)__get_free_page(GFP_ATOMIC | __GFP_NOWARN);
		mb();
		e->lend = e->mem ? LEND_LENT : LEND_REFUSED;
		ring();
	}
}

static int term_install(struct tty_driver *d, struct tty_struct *tty)
{
	return tty_port_install(&term_port[tty->index], d, tty);
}

/* Terminals belong to root, apart from calls that a user has made, and /dev/tty, which is the one he sits at */
static int term_open(struct tty_struct *tty, struct file *f)
{
	int r = tty_port_open(&term_port[tty->index], tty, f);

	if (!r && !capable(CAP_SYS_ADMIN) && MAJOR(file_inode(f)->i_rdev) != TTYAUX_MAJOR &&
	    term_owner[tty->index] != __kuid_val(current_euid()))
		return -EPERM;		/* the port counts this one, too, until it is closed */
	return r;
}

static void term_close(struct tty_struct *tty, struct file *f)
{
	tty_port_close(&term_port[tty->index], tty, f);
}

static void term_hangup(struct tty_struct *tty)
{
	tty_port_hangup(&term_port[tty->index]);
}

static unsigned int term_room(struct tty_struct *tty)
{
	struct port *p = &SHM->port[tty->index];
	unsigned int n;

	if (!p->open)
		return 1024;
	n = p->osz - (p->out_w - p->out_r);
	if (n < 8) {		/* the line discipline sleeps now without having tried to write: a tab needs 8 */
		p->stall = 1;
		mb();
		n = p->osz - (p->out_w - p->out_r);
	}
	return n;
}

static ssize_t term_write(struct tty_struct *tty, const u8 *b, size_t n)
{
	struct port *p = &SHM->port[tty->index];
	size_t done = ring_put(p, b, n);

	if (done < n) {
		p->stall = 1;
		mb();
		done += ring_put(p, b + done, n - done);
	}
	return done;
}

static unsigned int term_pending(struct tty_struct *tty)
{
	struct port *p = &SHM->port[tty->index];
	unsigned int n;

	p->stall = 1;	/* tell us when it drains */
	mb();
	n = p->open ? p->out_w - p->out_r : 0;
	if (!n)
		p->stall = 0;
	return n;
}

static void term_pull(int i);

static void term_pull_safe(int i)
{
	unsigned long flags;

	local_irq_save(flags);
	term_pull(i);
	local_irq_restore(flags);
}

static void term_unthrottle(struct tty_struct *tty)
{
	term_pull_safe(tty->index);
}

static const struct tty_operations term_ops = {
	.install = term_install, .open = term_open, .close = term_close, .hangup = term_hangup,
	.write = term_write, .write_room = term_room,
	.chars_in_buffer = term_pending, .unthrottle = term_unthrottle,
};
static int term_first(struct tty_port *t, struct tty_struct *tty)
{
	if (t != term_port)
		tty_ldisc_flush(tty);	/* what the session before did not read */
	if (!SHM->port[t - term_port].eof)	/* the end of an earlier connection: a program that had this terminal is still there */
		clear_bit(TTY_OTHER_CLOSED, &tty->flags);
	SHM->port[t - term_port].used = 1;
	tty->winsize.ws_col = SHM->port[t - term_port].size;
	tty->winsize.ws_row = SHM->port[t - term_port].size >> 16;
	return 0;
}

static void term_last(struct tty_port *t)
{
	unsigned long flags;

	SHM->port[t - term_port].used = 0;	/* term_pull() leaves it alone from now on */
	mb();
	tty_buffer_cancel_work(t);
	local_irq_save(flags);
	tty_buffer_free_all(t);			/* else every terminal keeps up to a kilobyte for ever */
	local_irq_restore(flags);
	ring();
}
static const struct tty_port_operations term_port_ops = { .activate = term_first, .shutdown = term_last };

static void term_retry(struct timer_list *t)
{
	int i;

	for (i = 0; i < NPORT; i++)
		term_pull_safe(i);
}
static DEFINE_TIMER(term_timer, term_retry);

/* Interrupts off. Moves typed characters to the line discipline while it has room. */
static void term_pull(int i)
{
	struct port *p = &SHM->port[i];
	struct tty_struct *tty = term_port[i].tty;
	bool eof = p->eof;	/* read first: once it is set, in_w is final */
	u32 n, k, got = 0;

	mb();
	n = p->in_w - p->in_r;

	if (tty && p->size) {		/* what the other side says about its window */
		tty->winsize.ws_col = p->size;
		tty->winsize.ws_row = p->size >> 16;
	}
	if (!p->open)			/* the ring may be gone */
		n = 0;
	if (tty && !eof)		/* a program of the last connection may have kept the terminal open */
		clear_bit(TTY_OTHER_CLOSED, &tty->flags);
	if (!tty || !p->used || (n && tty_throttled(tty)))
		return;
	mb();
	while (n) {
		k = min(n, p->isz - (p->in_r & (p->isz - 1)));
		k = min(k, 512u);	/* the buffer that is used last is kept: one of more than the limit would keep everything out for ever */
		k = tty_insert_flip_string(&term_port[i], p->in + (p->in_r & (p->isz - 1)), k);
		if (!k) {
			mod_timer(&term_timer, jiffies + 1);
			break;
		}
		mb();
		p->in_r += k;
		n -= k;
		got += k;
	}
	if (got) {
		ring();		/* room for more input */
		tty_flip_buffer_push(&term_port[i]);
	}
	/* the end of the input: readers get what is left and then 0 bytes */
	if (eof && !n && !test_and_set_bit(TTY_OTHER_CLOSED, &tty->flags))
		wake_up_interruptible(&tty->read_wait);
}

/* Core 1 rings the inter-core doorbell for new input, drained output and init. */
static DECLARE_WAIT_QUEUE_HEAD(heard_wq);	/* servers sleep here until somebody calls */
static unsigned int heard;
static irqreturn_t shm_irq(int irq, void *dev)
{
	int i;

	writel_relaxed(0xff, (void __iomem *)DOORBELL_IN_CLR);
	mb();
	SHM->pong = SHM->ping;
	for (i = 0; i < NSLOT; i++)
		lend(i);
	for (i = 0; i < NPORT; i++) {
		struct port *p = &SHM->port[i];

		term_pull(i);
		if (p->gone) {
			p->gone = 0;
			tty_port_tty_hangup(&term_port[i], false);
		}
		if (p->stall && (!p->open || p->out_w - p->out_r < p->osz)) {
			p->stall = 0;
			tty_port_tty_wakeup(&term_port[i]);
		}
	}
	if (SHM->heard != heard) {
		heard = SHM->heard;
		wake_up_interruptible(&heard_wq);
	}
	if (SHM->wake) {
		SHM->wake = 0;
		kill_cad_pid(SIGUSR1, 1);
	}
	return IRQ_HANDLED;
}

static void log_write(struct console *c, const char *b, unsigned int n)
{
	struct port *p = &SHM->port[0];
	int spin = 20000;

	while (n) {
		const char *nl = memchr(b, '\n', n);
		unsigned int k = nl ? nl - b : n, d = 0;

		while (d < k && spin--)
			d += ring_put(p, b + d, k - d);
		while (nl && spin-- && p->osz - (p->out_w - p->out_r) < 2)
			;
		if (nl)
			ring_put(p, "\r\n", 2);
		k += nl != NULL;
		b += k;
		n -= k;
	}
}

static struct tty_driver *log_device(struct console *c, int *index)
{
	*index = 0;
	return term_drv;
}

static struct console log_con = {
	.name = "hvc", .index = 0, .flags = CON_PRINTBUFFER,
	.write = log_write, .device = log_device,
};

static int __init log_init(void)
{
	if (SHM->magic == SHM_MAGIC)
		register_console(&log_con);
	return 0;
}
console_initcall(log_init);

static int __init term_init(int irq)
{
	int i;

	term_drv = tty_alloc_driver(NPORT, TTY_DRIVER_REAL_RAW | TTY_DRIVER_RESET_TERMIOS |
				    TTY_DRIVER_DYNAMIC_DEV | TTY_DRIVER_DYNAMIC_ALLOC);
	if (IS_ERR(term_drv))
		return PTR_ERR(term_drv);
	term_drv->driver_name = term_drv->name = "hvc";
	term_drv->major = 229;
	term_drv->type = TTY_DRIVER_TYPE_SYSTEM;
	term_drv->init_termios = tty_std_termios;
	tty_set_operations(term_drv, &term_ops);
	for (i = 0; i < NPORT; i++) {
		tty_port_init(&term_port[i]);
		tty_buffer_set_limit(&term_port[i], 1024);
		term_port[i].ops = &term_port_ops;
	}
	return tty_register_driver(term_drv) ?: request_irq(irq, shm_irq, 0, "core1", NULL);
}

/* ---- faults: a broken program dies alone, a broken kernel restarts the board ---- */
#define SCB(off)	((void __iomem *)(0xe000ed00 + (off)))
#define SHCSR		0x24
#define SHCSR_FAULTPENDED (BIT(12) | BIT(13) | BIT(14))
#define CFSR		0x28
#define HFSR		0x2c
#define MMFAR		0x34
#define BFAR		0x38
#define UNDEFINSTR	BIT(16)
#define IMPRECISERR	BIT(10)

#define SCRATCH(n)	((void __iomem *)(WD_SCRATCH + 4 * (n)))

static int note_panic(struct notifier_block *n, unsigned long x, void *msg)
{
	if (readl_relaxed(SCRATCH(0)) != WD_FAULT)
		writel_relaxed(WD_PANIC, SCRATCH(0));
	return NOTIFY_DONE;
}
static struct notifier_block panic_nb = { .notifier_call = note_panic };

static void calm(struct timer_list *t)
{
	writel_relaxed(CRASHES_KEY, (void __iomem *)CRASHES);
}
static DEFINE_TIMER(calm_timer, calm);

/* Counts restarts after errors; a minute without one, or a requested restart, clears it. */
static void __init count_crash(bool crash)
{
	u32 n = readl_relaxed((void __iomem *)CRASHES);

	n = !crash ? 0 : (n & ~255) == CRASHES_KEY ? min(n & 255, 200u) + 1 : 1;
	writel_relaxed(CRASHES_KEY | n, (void __iomem *)CRASHES);
	SHM->safe = n >= 3;
	mod_timer(&calm_timer, jiffies + 60 * HZ);
}

static void __init last_restart(void)
{
	u32 why = readl_relaxed(SCRATCH(0));
	bool crash = why == WD_FAULT || why == WD_PANIC || (why == WD_ARMED && readl_relaxed((void __iomem *)WD_REASON));

	if (why == WD_FAULT)
		pr_warn("last restart: kernel fault at pc %08x lr %08x address %08x\n", readl_relaxed(SCRATCH(1)),
			readl_relaxed(SCRATCH(2)), readl_relaxed(SCRATCH(3)));
	else if (why == WD_PANIC)
		pr_warn("last restart: kernel panic\n");
	else if (crash)
		pr_warn("last restart: watchdog, the system had stopped\n");
	writel_relaxed(0, SCRATCH(0));
	count_crash(crash);
	atomic_notifier_chain_register(&panic_notifier_list, &panic_nb);
}

/*
 * The floating-point unit. It is off until a program uses it: that instruction faults once, and the program becomes
 * the owner of its registers. They are saved only when another program wants the unit, so programs without
 * fractions pay nothing. The kernel itself never uses it, and exceptions do not stack its registers (FPCCR).
 */
#define CPACR		__iomem_ptr(0xe000ed88)
#define FPCCR		__iomem_ptr(0xe000ef34)
#define __iomem_ptr(a)	((void __iomem *)(a))
#define FPU_ON		(15 << 20)
static struct thread_info *fpu_owner;

static u32 **fpu_regs(struct thread_info *t) { return (u32 **)&t->vfpstate.hard.fpexc; }	/* 32 registers and FPSCR */
static void fpu_switch(bool on)
{
	writel_relaxed(on ? FPU_ON : 0, CPACR);
	dsb();
	isb();
}
static bool fpu_wanted(struct pt_regs *regs)	/* stopped at one of its instructions while it was off? */
{
	u16 h[2];

	return !(readl_relaxed(CPACR) & FPU_ON) && !copy_from_user(h, (void __user *)(regs->ARM_pc & ~1), 4) &&
		(h[0] & 0xec00) == 0xec00 && (h[1] & 0x0e00) == 0x0a00;
}
static bool fpu_take(void)
{
	struct thread_info *t = current_thread_info();
	u32 **mine = fpu_regs(t), *p, x;

	if (!*mine)
		*mine = kzalloc(33 * 4, GFP_ATOMIC);
	if (!*mine)
		return false;
	fpu_switch(true);
	if (fpu_owner) {
		p = *fpu_regs(fpu_owner);
		asm volatile(".fpu fpv5-sp-d16\n vstmia %0!, {s0-s31}\n vmrs %1, fpscr\n str %1, [%0]" : "+r"(p), "=&r"(x) : : "memory");
	}
	p = *mine;
	asm volatile(".fpu fpv5-sp-d16\n vldmia %0!, {s0-s31}\n ldr %1, [%0]\n vmsr fpscr, %1" : "+r"(p), "=&r"(x) : : "memory");
	fpu_owner = t;
	return true;
}
static void fpu_forget(struct thread_info *t)
{
	if (fpu_owner == t) {
		fpu_owner = NULL;
		if (t == current_thread_info())
			fpu_switch(false);
	}
	kfree(*fpu_regs(t));
	*fpu_regs(t) = NULL;
}

/*
 * Memory protection. A program reaches its own memory, the image in flash (read only) and the chip's devices;
 * the kernel, core 1 and other programs are out of its reach. The M33 has only eight regions, so they work like a
 * small TLB: at first only the stack is known, any other place faults once, and if it belongs to the program (its
 * list of mappings knows) it gets one of four regions in turn. The kernel sees everything, and looks at every
 * address that a program hands it (picolinux_room, behind access_ok).
 */
#define MPU(r)		__iomem_ptr(0xe000ed90 + (r))
#define MPU_RNR		MPU(8)
#define MPU_RBAR	MPU(0xc)
#define MPU_RLAR	MPU(0x10)
#define MPU_STACK	3		/* 0: flash, 1 and 2: devices */
#define MPU_LAST	7
#define FLASH_USER	0x10200000	/* /data begins here, with its keys and passwords */
#define DATA_OFF	0x200000
#define DATA_SIZE	0x1f0000	/* not the last sector: every UF2 image writes a block of 0xef there (RP2350-E10); blocks have 64 KB */
#define MMF_MAILBOX	MMF_HUGE_ZERO_PAGE	/* init, `service` and `update` asked for the mailbox; a new program does not inherit it */
static struct mm_struct *mpu_mm;	/* whose regions are loaded */
static struct { u32 from, to; } mpu_has[MPU_LAST + 1 - MPU_STACK];
static u8 mpu_turn;
static bool mpu_open = true;
#define MPU_KNOWN	12
#define MPU_SETS	4
struct mpu_set_ {	/* places that belong to a program, for picolinux_refill(); kept while others run, until it ends */
	struct mm_struct *mm;
	struct { u32 from, to; } at[MPU_KNOWN];
	u32 next;
};
static struct mpu_set_ mpu_sets[MPU_SETS], *mpu_now = mpu_sets;
static u8 mpu_oldest;
unsigned long picolinux_stack_end = ~0ul;	/* the highest place where the registers of the running program may be saved */

static void mpu_set(int i, u32 from, u32 to, u32 ap, u32 attr)	/* ap 1: read and write, 3: read only; from == to: none */
{
	writel_relaxed(i, MPU_RNR);
	writel_relaxed(0, MPU_RLAR);
	writel_relaxed(from | ap << 1, MPU_RBAR);
	if (from != to)
		writel_relaxed(((to - 1) & ~31) | attr << 1 | 1, MPU_RLAR);
	if (i >= MPU_STACK) {
		mpu_has[i - MPU_STACK].from = from;
		mpu_has[i - MPU_STACK].to = to;
	}
}
static bool mpu_vma(struct mm_struct *mm, u32 a, u32 *from, u32 *to)
{
	struct vm_area_struct *v = a < 0x20000000 ? NULL : find_vma(mm, a);

	if (test_bit(MMF_MAILBOX, &mm->flags)) {	/* the mailbox, and the pages of the connections with their commands */
		int i;

		if (a >= FLASH_USER && a < FLASH_USER + DATA_SIZE) {	/* `update` looks for its file there */
			*from = FLASH_USER;
			*to = FLASH_USER + DATA_SIZE;
			return true;
		}
		*from = a & PAGE_MASK;
		*to = *from + PAGE_SIZE;
		if (*from == SHM_ADDR)
			return true;
		for (i = 0; i < NSLOT; i++)
			if (*from && *from == (u32)SHM->sess[i].mem)
				return true;
	}
	if (!v || v->vm_start > a || v->vm_end <= a)	/* the last: mremap() makes a mapping shorter, but not its place in the tree */
		return false;
	*from = v->vm_start;
	*to = v->vm_end;
	return true;
}
#define GPIO_GROUP	997		/* besides root, its members reach the devices (/etc/group) */
static bool mpu_pins(struct task_struct *t)
{
	const struct cred *c = rcu_dereference_raw(t->cred);

	return uid_eq(c->euid, GLOBAL_ROOT_UID) || groups_search(c->group_info, KGIDT_INIT(GPIO_GROUP));
}
static void mpu_stack(struct mm_struct *mm, struct task_struct *t)	/* a program without memory: nothing at all */
{
	u32 from, to;
	int i;

	mpu_mm = mm;
	if (mm && mpu_now->mm != mm) {
		for (i = 0; i < MPU_SETS && mpu_sets[i].mm != mm; i++)
			;
		if (i == MPU_SETS) {
			i = mpu_oldest;
			mpu_oldest = (mpu_oldest + 1) % MPU_SETS;
			memset(&mpu_sets[i], 0, sizeof(mpu_sets[i]));
			mpu_sets[i].mm = mm;
		}
		mpu_now = &mpu_sets[i];
	}
	if (mm && mpu_pins(t) != mpu_open) {	/* the others may only read the time: TIMER0. A region binds the kernel, too, so its own TIMER1 must stay outside */
		mpu_open = !mpu_open;
		mpu_set(1, mpu_open ? 0x40000001 : 0x400b0001, mpu_open ? 0x60000000 : 0x400b8000, mpu_open ? 1 : 3, 1);
		mpu_set(2, 0xd0000001, mpu_open ? 0xd0040000 : 0xd0000001, 1, 1);
	}
	for (i = MPU_STACK; i <= MPU_LAST; i++)
		if (mpu_has[i - MPU_STACK].to)
			mpu_set(i, 0, 0, 0, 0);
	if (mm && mpu_vma(mm, mm->start_stack, &from, &to)) {
		mpu_set(MPU_STACK, from, to, 1, 0);
		picolinux_stack_end = to - 32;
	} else if (mm) {	/* it has lost its stack: its registers must not land in that of somebody else */
		static u32 nowhere[18] __aligned(8);

		picolinux_stack_end = (unsigned long)nowhere + 32;
	}
	dsb();
	isb();
}
static void mpu_know(struct mm_struct *mm, u32 from, u32 to)
{
	struct mpu_set_ *k = mpu_now;
	int i;

	if (k->mm != mm || test_bit(MMF_MAILBOX, &mm->flags))	/* its pages can go away without a word */
		return;
	for (i = 0; i < MPU_KNOWN; i++)
		if (k->at[i].to && from <= k->at[i].to && to >= k->at[i].from) {	/* neighbours share a region */
			k->at[i].from = min(from, k->at[i].from);
			k->at[i].to = max(to, k->at[i].to);
			return;
		}
	k->at[k->next].from = from;
	k->at[k->next].to = to;
	k->next = (k->next + 1) % MPU_KNOWN;
}
static bool mpu_load(u32 a)
{
	struct mm_struct *mm = current->mm;
	u32 from, to, x, y;
	int i;

	if (!mm || !mpu_vma(mm, a, &from, &to))
		return false;
	if (mm != mpu_mm)
		mpu_stack(mm, current);
	while (mpu_vma(mm, to, &x, &y) && !(mm->start_stack >= x && mm->start_stack < y))	/* neighbours share a region */
		to = y;
	for (i = MPU_STACK; i <= MPU_LAST; i++)
		if (from < mpu_has[i - MPU_STACK].to && to > mpu_has[i - MPU_STACK].from) {
			if (a >= mpu_has[i - MPU_STACK].from && a < mpu_has[i - MPU_STACK].to)
				return false;	/* it was allowed already: something else is wrong */
			mpu_set(i, 0, 0, 0, 0);		/* two regions must not overlap */
		}
	mpu_turn = mpu_turn % (MPU_LAST - MPU_STACK) + 1;
	mpu_set(MPU_STACK + mpu_turn, from, to, 1, 0);
	dsb();
	isb();
	mpu_know(mm, from, to);
	return true;
}

/*
 * A program that works with more places than there are regions comes back to the same ones all the time. The way
 * through the kernel, mostly waiting for the flash, takes some 30 us each time. So the fault is first looked at here,
 * in RAM and without saving the registers of the program: if the place is known to belong to the program and was not
 * unmapped since, it gets its region. Everything else goes the long way, which decides.
 * Nothing in here may call a function in flash or be interrupted: faults are above all interrupts.
 */
#define IN_RAM		__section(".data.fast,\"awx\",%progbits @") noinline
#define NOW(r)		(*(volatile u32 *)(0xe000ed00 + (r)))
u32 IN_RAM picolinux_refill(u32 lr);
u32 IN_RAM picolinux_refill(u32 lr)
{
	struct mm_struct *mm = current->mm;
	struct mpu_set_ *s = mpu_now;
	u32 a, from, to;
	int i, k;

	if (NOW(0x28) != 0x82 || (lr & 0xc) != 0xc)	/* only: data, at a known address, by a program */
		return 0;
	a = NOW(0x34);
	if (!mm || mm != mpu_mm || s->mm != mm)
		return 0;
	for (i = 0; !(a >= s->at[i].from && a < s->at[i].to); )
		if (++i == MPU_KNOWN)
			return 0;
	from = s->at[i].from;
	to = s->at[i].to;
	for (k = 0; k <= MPU_LAST - MPU_STACK; k++)
		if (a >= mpu_has[k].from && a < mpu_has[k].to)
			return 0;		/* it was allowed already: something else is wrong */
	for (k = 0; k <= MPU_LAST - MPU_STACK; k++)
		if (from < mpu_has[k].to && to > mpu_has[k].from) {	/* two regions must not overlap */
			if (!k)
				return 0;
			NOW(0x98) = MPU_STACK + k;
			NOW(0xa0) = 0;
			mpu_has[k].from = mpu_has[k].to = 0;
		}
	k = mpu_turn == MPU_LAST - MPU_STACK ? 1 : mpu_turn + 1;
	mpu_turn = k;
	mpu_has[k].from = from;
	mpu_has[k].to = to;
	NOW(0x98) = MPU_STACK + k;
	NOW(0xa0) = 0;
	NOW(0x9c) = from | 1 << 1;
	NOW(0xa0) = ((to - 1) & ~31) | 1;
	NOW(0x28) = 0x82;
	dsb();
	isb();
	return 1;
}
asm("	.pushsection .data.fast,\"awx\",%progbits\n"
"	.align	2\n"
"	.thumb_func\n"
"	.global	picolinux_memfault\n"
"	.type	picolinux_memfault, %function\n"
"picolinux_memfault:\n"
"	push	{r0, lr}\n"
"	mov	r0, lr\n"
"	bl	picolinux_refill\n"
"	cmp	r0, #0\n"
"	pop	{r1, lr}\n"
"	it	ne\n"
"	bxne	lr\n"			/* back into the program, which tries again */
"	ldr	r0, =__invalid_entry\n"
"	bx	r0\n"
"	.ltorg\n"
"	.popsection\n");
/*
 * Nothing but room. The kernel runs from flash through a cache of 16 KB, so where its parts lie decides which of them
 * push each other out: moving the rest of it by some hundred bytes makes a line of output 62 to 96 us (measured with
 * test/c/output.c in the simulator, XIP=1). This much was good for this version. To be tried again when the kernel changes.
 */
asm("	.pushsection .text.rp2350_sched_clock,\"ax\",%progbits\n	.space	1024\n	.popsection\n");
static struct { struct mm_struct *mm; u32 from, to; int maps; } room;	/* the last answer: the next question is mostly about the same place */
void picolinux_mapped(struct mm_struct *mm, u32 from, u32 to)	/* new memory: its first use needs no search */
{
	if (mm == mpu_mm && from >= 0x20000000)
		mpu_know(mm, from, to);
}
void picolinux_unmapped(struct mm_struct *mm, u32 from, u32 to)	/* the memory is about to belong to somebody else; to 0: all of it */
{
	int i, k;

	room.mm = NULL;
	for (k = 0; k < MPU_SETS; k++) {	/* also when it is not the one that runs */
		if (mpu_sets[k].mm != mm)
			continue;
		if (!to)
			memset(&mpu_sets[k], 0, sizeof(mpu_sets[k]));
		for (i = 0; i < MPU_KNOWN; i++)
			if (from < mpu_sets[k].at[i].to && to > mpu_sets[k].at[i].from)
				mpu_sets[k].at[i].from = mpu_sets[k].at[i].to = 0;
	}
	if (mm != mpu_mm)
		return;
	if (!to || (from < mpu_has[0].to && to > mpu_has[0].from)) {
		mpu_stack(to ? mm : NULL, current);
		return;
	}
	for (i = MPU_STACK + 1; i <= MPU_LAST; i++)
		if (from < mpu_has[i - MPU_STACK].to && to > mpu_has[i - MPU_STACK].from)
			mpu_set(i, 0, 0, 0, 0);
	dsb();
	isb();
}
static noinline unsigned long look_for_room(struct mm_struct *mm, unsigned long a)
{
	u32 from, to, x = a;

	if (!mm)
		return ~0ul;
	if (a >= 0x10000000 && a < FLASH_USER)
		return FLASH_USER - a;
	if (mpu_vma(mm, x, &from, &to)) {
		u32 first = from;

		do
			x = to;
		while (mpu_vma(mm, x, &from, &to));
		if (!test_bit(MMF_MAILBOX, &mm->flags)) {
			room.from = first;
			room.to = x;
			room.maps = mm->map_count;
			room.mm = mm;
		}
	}
	return x - a;
}
unsigned long picolinux_room(unsigned long a)	/* how many bytes from here on belong to the running program; asked thousands of times a second */
{
	struct mm_struct *mm = current->mm;

	if (likely(mm && mm == room.mm && a - room.from < room.to - room.from && mm->map_count == room.maps))
		return room.to - a;
	return look_for_room(mm, a);
}
static int __init serial_init(void)	/* /proc/cpuinfo: the number that pico_get_unique_board_id() gives, and picotool */
{
	system_serial_low = readl_relaxed(__iomem_ptr(0x40130000));	/* OTP, CHIPID0 to 3, 16 bits in each row */
	system_serial_high = readl_relaxed(__iomem_ptr(0x40130004));
	return 0;
}
arch_initcall(serial_init);
static void __init mpu_init(void)
{
	writel_relaxed(0x04aa, MPU(0x30));	/* 0: memory, written through; 1: devices */
	mpu_set(0, 0x10000000, FLASH_USER, 3, 0);
	mpu_set(1, 0x40000001, 0x60000000, 1, 1);
	mpu_set(2, 0xd0000001, 0xd0040000, 1, 1);
	mpu_stack(NULL, current);
	writel_relaxed(5, MPU(4));		/* on; the kernel keeps the normal map */
	dsb();
	isb();
}

void v7m_fault(struct pt_regs *regs, unsigned long exc, unsigned long lr);
asmlinkage void v7m_fault(struct pt_regs *regs, unsigned long exc, unsigned long lr)
{
	u32 cfsr = readl_relaxed(SCB(CFSR)), hfsr = readl_relaxed(SCB(HFSR));
	u32 addr = cfsr & BIT(15) ? readl_relaxed(SCB(BFAR)) :
		   cfsr & BIT(7) ? readl_relaxed(SCB(MMFAR)) : regs->ARM_pc;

	writel_relaxed(cfsr, SCB(CFSR));
	writel_relaxed(hfsr, SCB(HFSR));
	/* an overflowing stack also pends a second fault while this one is entered */
	writel_relaxed(readl_relaxed(SCB(SHCSR)) & ~SHCSR_FAULTPENDED, SCB(SHCSR));
	if ((lr & 0xc) == 0xc && exc >= 4 && exc <= 7) {	/* from thread mode */
		if (exc == 6 && fpu_wanted(regs) && fpu_take())
			return;
		if (exc == 4 && (cfsr & 0xff) == (cfsr & 0x83) && mpu_load(addr))
			return;
		pr_info("%s[%d]: fault %lu at pc %08lx, address %08x, status %08x%s\n",
			current->comm, current->pid, exc, regs->ARM_pc, addr, cfsr,
			!mpu_open && ((addr >> 28) == 4 || (addr >> 28) == 5 || (addr >> 28) == 13) ? ": pins are for root and the group gpio" : "");
		if (cfsr & UNDEFINSTR)
			force_sig(SIGILL);
		else
			force_sig(cfsr & IMPRECISERR ? SIGBUS : SIGSEGV);
		return;
	}
	writel_relaxed(regs->ARM_pc, SCRATCH(1));
	writel_relaxed(regs->ARM_lr, SCRATCH(2));
	writel_relaxed(addr, SCRATCH(3));
	writel_relaxed(WD_FAULT, SCRATCH(0));
	pr_emerg("kernel fault %lu: pc %08lx lr %08lx sp %08lx address %08x status %08x/%08x in %s\n",
		 exc, regs->ARM_pc, regs->ARM_lr, regs->ARM_sp, addr, cfsr, hfsr, current->comm);
	panic("exception");
}

/* The M33 checks every push against PSPLIM: programs have 3 KB stacks and no guard page. */
static int on_thread(struct notifier_block *n, unsigned long cmd, void *t)
{
	struct task_struct *p = container_of(t, struct task_struct, thread_info);
	unsigned long lim = 0;

	if (cmd == THREAD_NOTIFY_SWITCH && p->mm)
		lim = ALIGN(p->mm->context.end_brk, 8);
	if (cmd == THREAD_NOTIFY_SWITCH || cmd == THREAD_NOTIFY_FLUSH)
		asm volatile(".arch_extension sec\n.arch armv8-m.main\nmsr psplim, %0" : : "r" (lim));
	if (cmd == THREAD_NOTIFY_SWITCH && p->mm && (p->mm != mpu_mm || !mpu_has[0].to))
		mpu_stack(p->mm, p);
	if (cmd == THREAD_NOTIFY_SWITCH && (t == fpu_owner) != !!(readl_relaxed(CPACR) & FPU_ON))
		fpu_switch(t == fpu_owner);
	else if (cmd == THREAD_NOTIFY_COPY)
		*fpu_regs(t) = NULL;
	else if (cmd == THREAD_NOTIFY_FLUSH || cmd == THREAD_NOTIFY_EXIT)
		fpu_forget(t);
	return NOTIFY_DONE;
}
static struct notifier_block thread_nb = { .notifier_call = on_thread };

static DEFINE_MUTEX(cmd_lock);

/* ---- flash storage: core 1 does the work while Linux waits in RAM ---- */
#define SECTOR		4096
#define BLOCK		0x10000		/* erased at once: 0.09 s, sector by sector 0.6 s */
#define STAGE		0x7c000	/* boot/update.h */
#define STAGE_SIZE	0x2000

static int flash_op(u32 cmd, u32 a0, u32 a1, u32 a2)
{
	struct shm *s = SHM;
	unsigned long flags;

	local_irq_save(flags);
	s->a0 = a0;
	s->a1 = a1;
	s->a2 = a2;
	mb();
	s->cmd = cmd;
	ring();
	s->park();	/* returns when the flash can be executed again */
	local_irq_restore(flags);
	return s->cmd_ret;
}

static bool blank;	/* nothing was ever written: erasing can be skipped */
static bool is_blank(u32 off, size_t len)
{
	const u32 *p = (const u32 *)(0x10000000 + off);

	for (len /= 4; len; len--)
		if (*p++ != ~0u)
			return false;
	return true;
}

static int data_erase(struct mtd_info *m, struct erase_info *e)
{
	u32 o, ret = 0;

	mutex_lock(&cmd_lock);
	for (o = e->addr; o < e->addr + e->len && !ret; o += BLOCK) {
		if (blank && is_blank(DATA_OFF + o, BLOCK))
			continue;
		ret = flash_op(CMD_ERASE, DATA_OFF + o, BLOCK, 0);
		cond_resched();
	}
	mutex_unlock(&cmd_lock);
	if (ret)
		e->fail_addr = o - BLOCK;
	return ret ? -EIO : 0;
}

static int data_read(struct mtd_info *m, loff_t from, size_t len, size_t *done, u_char *b)
{
	memcpy(b, (void *)(0x10000000 + DATA_OFF + (u32)from), len);
	*done = len;
	return 0;
}

static int data_write(struct mtd_info *m, loff_t to, size_t len, size_t *done, const u_char *b)
{
	u32 o = DATA_OFF + (u32)to, n;
	int ret = 0;

	mutex_lock(&cmd_lock);
	for (; len && !ret; len -= n, b += n, o += n, *done += ret ? 0 : n) {
		n = !(o & 255) && len > 256 && (u32)b >= 0x20000000 ? min_t(u32, len & ~255, SECTOR) : min_t(u32, len, 256 - (o & 255));
		ret = flash_op(CMD_PROG, o, (u32)b, n);
	}
	mutex_unlock(&cmd_lock);
	return ret ? -EIO : 0;
}

static struct mtd_info data_mtd = {
	.name = "data",
	.type = MTD_NORFLASH,
	.flags = MTD_CAP_NORFLASH,
	.size = DATA_SIZE,
	.erasesize = BLOCK,
	.writesize = 1,
	.writebufsize = 1,
	.owner = THIS_MODULE,
	._erase = data_erase,
	._read = data_read,
	._write = data_write,
};

/* ---- /dev/pico: write a request, read the answer; one user at a time ---- */
static DEFINE_MUTEX(req_lock);

static int ctl_open(struct inode *i, struct file *f)
{
	f->private_data = NULL;		/* the misc layer leaves its own pointer here */
	return mutex_lock_interruptible(&req_lock);
}

/* cmd_lock held. Hands s->req to core 1 and waits for the answer. */
static int request(struct shm *s)
{
	int ms = 12000;

	mb();
	s->cmd = CMD_REQ;
	ring();
	while (s->cmd != CMD_NONE && ms--)
		usleep_range(500, 1000);
	return s->cmd == CMD_NONE ? s->cmd_ret : -ETIMEDOUT;
}

/*
 * "scope CHANNEL RATE": core 1 fills a buffer from the ADC by DMA. The buffer belongs to the
 * open file, so it stays valid until the capture is over even if the program is killed.
 */
#define SCOPE_SIZE	4096

static int scope_wait(void)
{
	int ret, tries = 400;

	do {
		mutex_lock(&cmd_lock);
		strscpy(SHM->req, "scoped", sizeof(SHM->req));
		ret = request(SHM);
		if (!ret)
			ret = SHM->reply[0] == 'b';
		mutex_unlock(&cmd_lock);
		if (ret == 1)
			msleep(10);
	} while (ret == 1 && tries--);
	return ret;
}

static int ctl_release(struct inode *i, struct file *f)
{
	if (f->private_data && !scope_wait())
		kfree(f->private_data);
	mutex_unlock(&req_lock);
	return 0;
}

/* What users other than root may ask for: the LED, the button, measuring, and calls to other computers */
static bool ctl_harmless(const char *q)
{
	static const char ok[] = "led \0button\0scope\0ifcfg\0net\0look\0ping\0udp\0dial \0line \0accept \0scan\0newkey\0";
	const char *p;

	for (p = ok; *p; p += strlen(p) + 1)
		if (!strncmp(q, p, strlen(p)))
			return true;
	return false;
}

/*
 * "accept PORT [MS]": sleeps until somebody calls that port, or for so long; the answer is empty when nobody did. Others can use the device meanwhile. Both locks are held on
 * the way in and out. A port belongs to the user who has asked for it in the last seconds.
 */
static int ctl_accept(struct shm *s, unsigned int port, unsigned long ms)
{
	static struct { u16 port, uid; unsigned long last; } own[3];
	u16 uid = __kuid_val(current_euid());
	int i, k = -1, ret;

	if (!port || port > 65535 || (port < 1024 && !capable(CAP_NET_BIND_SERVICE)))
		return port && port < 1024 ? -EACCES : -EINVAL;
	for (i = 0; i < ARRAY_SIZE(own); i++) {
		bool now = own[i].port && time_before(jiffies, own[i].last + 6 * HZ);

		if (now && own[i].port == port && own[i].uid != uid && !capable(CAP_NET_ADMIN))
			return -EADDRINUSE;
		if (!now || own[i].port == port)
			k = k < 0 || own[i].port == port ? i : k;
	}
	if (k < 0)
		return -EMFILE;
	own[k].port = port;
	own[k].uid = uid;
	for (;;) {
		unsigned int seen = s->heard;
		long e;

		own[k].last = jiffies;
		snprintf(s->req, sizeof(s->req), "accept %u", port);
		s->reply[0] = 0;
		ret = request(s);
		if (ret || s->reply[0] || !ms)
			return ret;
		mutex_unlock(&cmd_lock);
		mutex_unlock(&req_lock);
		e = wait_event_interruptible_timeout(heard_wq, s->heard != seen,
						     min(msecs_to_jiffies(ms), (unsigned long)HZ));
		ms = ms == ULONG_MAX ? ms : ms > 1000 ? ms - 1000 : 0;
		mutex_lock(&req_lock);
		mutex_lock(&cmd_lock);
		if (e < 0)
			return -EINTR;
	}
}

static int ctl_accept_req(struct shm *s)
{
	char *e;
	unsigned int port = simple_strtoul(s->req + 7, &e, 10);

	return ctl_accept(s, port, *e == ' ' ? simple_strtoul(e + 1, NULL, 10) : ULONG_MAX);
}

static ssize_t ctl_write(struct file *f, const char __user *b, size_t n, loff_t *p)
{
	struct shm *s = SHM;
	int ret;

	if (n >= sizeof(s->req) - 12)
		return -EINVAL;
	mutex_lock(&cmd_lock);
	memset(s->req, 0, sizeof(s->req));
	s->reply[0] = 0;
	if (copy_from_user(s->req, b, n)) {
		mutex_unlock(&cmd_lock);
		return -EFAULT;
	}
	if (!capable(CAP_SYS_ADMIN) && !ctl_harmless(s->req)) {
		mutex_unlock(&cmd_lock);
		return -EPERM;
	}
	if (!strcmp(s->req, "mailbox")) {
		mutex_unlock(&cmd_lock);
		set_bit(MMF_MAILBOX, &current->mm->flags);
		return n;
	}
	if (!strcmp(s->req, "format")) {
		struct erase_info e = { .len = DATA_SIZE };

		blank = true;
		mutex_unlock(&cmd_lock);
		ret = data_erase(&data_mtd, &e);
		return ret ? ret : n;
	}
	if (!strncmp(s->req, "stage ", 6)) {	/* where the pieces of a new version lie, for the boot stage; the word by which it knows the record comes last */
		const char __user *from = (const char __user *)simple_strtoul(s->req + 6, NULL, 16);
		u32 o = STAGE_SIZE;
		u8 page[256] __aligned(4);

		ret = flash_op(CMD_ERASE, STAGE, 0, 0) || flash_op(CMD_ERASE, STAGE + SECTOR, 0, 0) ? -EIO : 0;
		while (o && !ret) {
			o -= sizeof(page);
			if (copy_from_user(page, from + o, sizeof(page)))
				ret = -EFAULT;
			else if (flash_op(CMD_PROG, STAGE + o, (u32)page, sizeof(page)))
				ret = -EIO;
		}
		mutex_unlock(&cmd_lock);
		return ret ? ret : n;
	}
	if (!strcmp(s->req, "button")) {	/* shares a wire with the flash chip */
		s->reply[0] = '0' + flash_op(CMD_BUTTON, 0, 0, 0);
		s->reply[1] = 0;
		mutex_unlock(&cmd_lock);
		f->f_pos = 0;
		return n;
	}
	if (!strncmp(s->req, "scope ", 6)) {
		unsigned int ch, rate;
		char *e;

		if (!f->private_data)
			f->private_data = kmalloc(SCOPE_SIZE, GFP_KERNEL);
		if (!f->private_data) {
			mutex_unlock(&cmd_lock);
			return -ENOMEM;
		}
		ch = simple_strtoul(s->req + 6, &e, 10);	/* only two numbers are the caller's: the third says where core 1 writes */
		rate = simple_strtoul(e + 1, NULL, 10);
		snprintf(s->req, sizeof(s->req), "scope %u %u %lu", ch, rate, (unsigned long)f->private_data);
	}
	ret = strncmp(s->req, "accept ", 7) ? request(s) : ctl_accept_req(s);
	if (!ret && (!strncmp(s->req, "dial ", 5) || !strncmp(s->req, "accept ", 7)) && s->reply[0] > '0' && s->reply[0] < '0' + NPORT)
		term_owner[s->reply[0] - '0'] = __kuid_val(current_euid());
	mutex_unlock(&cmd_lock);
	f->f_pos = 0;
	return ret ? ret : n;
}

static ssize_t ctl_read(struct file *f, char __user *b, size_t n, loff_t *p)
{
	if (f->private_data)
		return scope_wait() ? -EIO : simple_read_from_buffer(b, n, p, f->private_data, SCOPE_SIZE);
	return simple_read_from_buffer(b, n, p, SHM->reply, strnlen(SHM->reply, sizeof(SHM->reply)));
}

static const struct file_operations ctl_fops = {
	.open = ctl_open, .release = ctl_release, .write = ctl_write, .read = ctl_read,
};
static struct miscdevice ctl_dev = { .minor = 240, .name = "pico", .fops = &ctl_fops };

static int rp2350_restart(struct sys_off_data *d)
{
	mdelay(50);	/* let the last console output reach USB */
	SHM->cmd = d->cmd && !strcmp(d->cmd, "bootsel") ? CMD_BOOTSEL : CMD_REBOOT;
	ring();
	mdelay(3000);
	return NOTIFY_DONE;
}

static int rp2350_power_off(struct sys_off_data *d)
{
	int i;

	local_irq_disable();
	for (i = 0; i < 2; i++)		/* nothing may wake this core */
		writel(~0u, (void __iomem *)(0xe000e180 + 4 * i));
	writel(0, (void __iomem *)0xe000e010);
	SHM->cmd = CMD_HALT;
	ring();
	SHM->park();
	return NOTIFY_DONE;
}

static int __init rp2350_init(void)
{
	struct device_node *np;
	int irq;

	np = of_find_compatible_node(NULL, NULL, "picolinux,mailbox");
	irq = np ? irq_of_parse_and_map(np, 0) : 0;
	register_sys_off_handler(SYS_OFF_MODE_RESTART, SYS_OFF_PRIO_HIGH,
				 rp2350_restart, NULL);
	register_sys_off_handler(SYS_OFF_MODE_POWER_OFF, SYS_OFF_PRIO_DEFAULT,
				 rp2350_power_off, NULL);
	pr_info("PicoLinux, created by Andrei-Alexandru Staicu\n");
	last_restart();
	writel_relaxed(readl_relaxed(FPCCR) & ~(BIT(31) | BIT(30) | BIT(0)), FPCCR);
	fpu_switch(false);
	thread_register_notifier(&thread_nb);
	if (!SHM->safe)		/* after three restarts in a row it might be this that goes wrong */
		mpu_init();
	misc_register(&ctl_dev);
	blank = is_blank(DATA_OFF, DATA_SIZE);
	mtd_device_register(&data_mtd, NULL, 0);
	return term_init(irq);
}
device_initcall(rp2350_init);
#include "folder.c"
