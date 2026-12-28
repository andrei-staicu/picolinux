/* SPDX-License-Identifier: GPL-2.0 */
/* Mailbox shared by Linux (core 0) and the USB/network side (core 1), in SCRATCH_X. */
#ifndef PICOLINUX_SHM_H
#define PICOLINUX_SHM_H
#define SHM_ADDR	0x20080000u
#define SHM_MAGIC	0x32584e50u	/* "PNX2" */
/* Why the board restarted: watchdog scratch registers 0-3, which survive a reset */
#define WD_REASON	0x400d8008u
#define WD_SCRATCH	0x400d800cu
#define WD_CLEAN	0x4b4f5250u	/* "PROK" */
#define WD_ARMED	0x444d5241u	/* "ARMD": Linux runs and the watchdog watches */
#define WD_PANIC	0x434e4150u	/* "PANC" */
#define WD_FAULT	0x544c4650u	/* "PFLT": pc, lr, address */
#define CRASHES		0x401000b0u	/* POWMAN scratch 0, always on: "SAF" and a count */
#define CRASHES_KEY	0x53414600u
#define NSLOT		8		/* connections with a terminal in Linux: SSH sessions, web requests, calls */
#define NSSH		6		/* so many of them may be SSH sessions */
#define NPORT		(1 + NSLOT)	/* console 0 is USB */
#define CMD_NONE	0u
#define CMD_REBOOT	1u
#define CMD_BOOTSEL	2u
#define CMD_REQ		3u		/* text request in req[], answer in reply[] */
#define CMD_ERASE	4u		/* a0 = flash offset (one 4 KiB sector) */
#define CMD_BUTTON	6u		/* is the BOOTSEL button pressed? */
#define CMD_HALT	7u		/* off, until the BOOTSEL button is pressed */
#define CMD_PROG	5u		/* a0 = flash offset, a1 = RAM source, a2 = length, within a page */
/* Each core wakes the other with its SIO doorbell (interrupt 26 on both). */
#define DOORBELL_OUT_SET 0xd0000180u
#define DOORBELL_IN_CLR	0xd000018cu
#define RING_CORE1()	(*(volatile unsigned int *)DOORBELL_OUT_SET = 1)
struct port {				/* ring sizes are powers of two; counters run free */
	volatile unsigned int out_w, out_r, in_w, in_r, open, stall, used, eof;	/* stall: Linux waits for room; used: a program has it open; eof: no more input */
	volatile unsigned int size;	/* of the terminal: columns, rows << 16; 0 when unknown */
	volatile unsigned int gone;	/* the other side of a connection to a server has vanished: hang up */
	unsigned int osz, isz;
	unsigned char *out, *in;
};
/* Session life: 0 idle -> 1 wanted (core 1) -> 2 running (init) -> 3 ended (init) -> 0 */
struct sess {
	volatile unsigned int st, hup, tty;
	volatile int pid, status;
	char *cmd;			/* empty: interactive shell */
	volatile unsigned int lend;	/* the page of memory that core 1 has from Linux for this one, see below */
	void *mem;
};
/* A connection needs a page. Core 1 asks (WANT), the driver answers in its interrupt (LENT or REFUSED), and gets
 * it BACK at the end. No process takes part, so nothing that happens to one can lose the page. */
#define LEND_NONE	0u
#define LEND_WANT	1u
#define LEND_LENT	2u
#define LEND_REFUSED	3u
#define LEND_BACK	4u
#define LEND_KEEP	10		/* pages that must be free besides: a shell, a command and some room */
#define NSVC 8			/* services: /etc/init.d/NAME, looked after by init */
struct svc {
	unsigned int since;		/* the second of its last start or end */
	int pid;			/* 0 when it is not running */
	unsigned char want, fails, code, sig;	/* 1: keep it running; how often it has failed in a row; how it ended */
	char name[20];
};
/* Who has logged in, and who has tried: written by core 1, read by `last`. In RAM only, so it begins anew with every start.
 * Times are seconds since the board was switched on. how: 'p' password, '1' to '4' a key, 'w' the page's password */
#define NVISIT 10
struct visit { unsigned int in, out, ip; unsigned char how, slot, spare[2]; };
struct miss { unsigned int when, ip; unsigned short n; unsigned char how, spare; };	/* n: so often from there */
/* The firewall: the first rule that fits a new connection decides, and without one it may come in. Written by `firewall`. */
#define NRULE 12
#define FW_SHUT 255			/* rules: nobody comes in, while they are changed or when they could not be read */
struct rule { unsigned int net; unsigned short port; unsigned char bits, allow; };	/* net as in a packet; port 0: every one */
struct shm {
	unsigned int magic;
	struct port port[NPORT];
	struct sess sess[NSLOT];
	volatile unsigned int cmd, a0, a1, a2, parked, wake, epoch, attached;
	volatile unsigned int safe;		/* three restarts after errors in a row */
	volatile unsigned int heard;		/* counts connections that came in for servers */
	volatile unsigned int ping, pong;	/* core 1 asks once a second, Linux must echo */
	volatile int cmd_ret;
	void (*park)(void);		/* in RAM: holds Linux while flash is busy */
	char req[256];
	char reply[768];
	unsigned char out0[1024], in0[256];
	struct svc svc[NSVC];		/* belongs to init; `service` writes here and sends init a SIGHUP */
	struct visit visit[NVISIT]; struct miss miss[NVISIT];
	struct rule rule[NRULE];
	volatile unsigned int visits, rules, turned;	/* logins so far; rules in use; connections that they kept out */
};
#endif
