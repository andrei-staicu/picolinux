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
#include "../tty/hvc/hvc_console.h"
#include "shm.h"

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

/* ---- consoles over the mailbox: hvc0 is USB, hvc1.. are SSH sessions ---- */
#define SHM		((struct shm *)SHM_ADDR)
#define SIO_BASE	0xd0000000
#define DOORBELL_IN_CLR	(SIO_BASE + 0x18c)

static struct hvc_struct *cons[NPORT];

static ssize_t shm_put(u32 vt, const u8 *b, size_t n)
{
	struct port *p = &SHM->port[vt];
	u32 w = p->out_w;
	size_t i;

	if (!p->open)
		return n;	/* nobody there any more */
	n = min_t(size_t, n, p->osz - (w - p->out_r));
	for (i = 0; i < n; i++)
		p->out[(w + i) & (p->osz - 1)] = b[i];
	mb();
	p->out_w = w + n;
	return n;
}

static ssize_t shm_get(u32 vt, u8 *b, size_t n)
{
	struct port *p = &SHM->port[vt];
	u32 r = p->in_r;
	size_t i;

	n = min_t(size_t, n, p->in_w - r);
	mb();
	for (i = 0; i < n; i++)
		b[i] = p->in[(r + i) & (p->isz - 1)];
	mb();
	p->in_r = r + n;
	return n;
}

/* Core 1 rings the inter-core doorbell for new input and for init. */
static irqreturn_t shm_irq(int irq, void *dev)
{
	int i, more = 0;

	writel_relaxed(0xff, (void __iomem *)DOORBELL_IN_CLR);
	mb();
	for (i = 0; i < NPORT; i++)
		if (cons[i])
			more |= hvc_poll(cons[i]);
	if (more)
		hvc_kick();
	if (SHM->wake) {
		SHM->wake = 0;
		kill_cad_pid(SIGUSR1, 1);
	}
	return IRQ_HANDLED;
}

static int shm_irq_add(struct hvc_struct *hp, int irq)
{
	hp->irq_requested = irq != 0;	/* no need to poll */
	return 0;
}

static void shm_irq_del(struct hvc_struct *hp, int irq)
{
	hp->irq_requested = 0;
}

static const struct hv_ops shm_ops = {
	.get_chars = shm_get,
	.put_chars = shm_put,
	.notifier_add = shm_irq_add,
	.notifier_del = shm_irq_del,
	.notifier_hangup = shm_irq_del,
};

static int __init shm_console_init(void)
{
	return SHM->magic == SHM_MAGIC ? hvc_instantiate(0, 0, &shm_ops) : -ENODEV;
}
console_initcall(shm_console_init);

static DEFINE_MUTEX(cmd_lock);

/* ---- flash storage: core 1 does the work while Linux waits in RAM ---- */
#define DATA_OFF	0x200000
#define DATA_SIZE	0x200000
#define SECTOR		4096
static bool blank;	/* nothing was ever written: erasing can be skipped */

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
	mb();
	s->park();	/* returns when the flash can be executed again */
	local_irq_restore(flags);
	return s->cmd_ret;
}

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
	for (o = e->addr; o < e->addr + e->len && !ret; o += SECTOR) {
		if (blank && is_blank(DATA_OFF + o, SECTOR))
			continue;
		ret = flash_op(CMD_ERASE, DATA_OFF + o, 0, 0);
		cond_resched();
	}
	mutex_unlock(&cmd_lock);
	if (ret)
		e->fail_addr = o - SECTOR;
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
		n = min_t(u32, len, 256 - (o & 255));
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
	.erasesize = 0x8000,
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
	return mutex_lock_interruptible(&req_lock);
}

static int ctl_release(struct inode *i, struct file *f)
{
	mutex_unlock(&req_lock);
	return 0;
}

static ssize_t ctl_write(struct file *f, const char __user *b, size_t n, loff_t *p)
{
	struct shm *s = SHM;
	int ret, ms = 12000;

	if (n >= sizeof(s->req))
		return -EINVAL;
	mutex_lock(&cmd_lock);
	memset(s->req, 0, sizeof(s->req));
	s->reply[0] = 0;
	if (copy_from_user(s->req, b, n)) {
		mutex_unlock(&cmd_lock);
		return -EFAULT;
	}
	if (!strcmp(s->req, "format")) {
		struct erase_info e = { .len = DATA_SIZE };

		blank = true;
		mutex_unlock(&cmd_lock);
		ret = data_erase(&data_mtd, &e);
		return ret ? ret : n;
	}
	mb();
	s->cmd = CMD_REQ;
	while (s->cmd != CMD_NONE && ms--)
		usleep_range(500, 1000);
	ret = s->cmd == CMD_NONE ? s->cmd_ret : -ETIMEDOUT;
	mutex_unlock(&cmd_lock);
	f->f_pos = 0;
	return ret ? ret : n;
}

static ssize_t ctl_read(struct file *f, char __user *b, size_t n, loff_t *p)
{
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
	mdelay(3000);
	return NOTIFY_DONE;
}

static int __init rp2350_init(void)
{
	struct device_node *np;
	int irq, i;

	np = of_find_compatible_node(NULL, NULL, "picolinux,mailbox");
	irq = np ? irq_of_parse_and_map(np, 0) : 0;
	register_sys_off_handler(SYS_OFF_MODE_RESTART, SYS_OFF_PRIO_HIGH,
				 rp2350_restart, NULL);
	misc_register(&ctl_dev);
	blank = is_blank(DATA_OFF, DATA_SIZE);
	mtd_device_register(&data_mtd, NULL, 0);
	for (i = 0; i < NPORT; i++) {
		cons[i] = hvc_alloc(i, irq, &shm_ops, 128);
		if (IS_ERR(cons[i]))
			cons[i] = NULL;
	}
	return request_irq(irq, shm_irq, 0, "core1", NULL);
}
device_initcall(rp2350_init);
