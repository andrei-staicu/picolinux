/* PicoLinux userspace: tiny libc-free runtime. */
#ifndef PICO_H
#define PICO_H
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8;
typedef unsigned long long u64; typedef long long s64;
typedef __SIZE_TYPE__ size_t; typedef long ssize_t;
#define NULL ((void *)0)
#include <stdarg.h>
/* syscalls */
long sys(long nr, ...);
#define NR_exit 1
#define NR_read 3
#define NR_write 4
#define NR_open 5
#define NR_close 6
#define NR_link 9
#define NR_unlink 10
#define NR_execve 11
#define NR_chdir 12
#define NR_lseek 19
#define NR_getpid 20
#define NR_mount 21
#define NR_sync 36
#define NR_kill 37
#define NR_rename 38
#define NR_mkdir 39
#define NR_rmdir 40
#define NR_umount2 52
#define NR_ioctl 54
#define NR_setpgid 57
#define NR_dup2 63
#define NR_setsid 66
#define NR_symlink 83
#define NR_reboot 88
#define NR_syslog 103
#define NR_wait4 114
#define NR_sysinfo 116
#define NR_uname 122
#define NR_nanosleep 407
#define NR_poll 168
#define NR_sigaction 174
#define NR_getcwd 183
#define NR_vfork 190
#define NR_mmap2 192
#define NR_stat64 195
#define NR_lstat64 196
#define NR_getdents64 217
#define NR_clock_gettime 403
#define NR_pipe2 359
#define NR_sigprocmask 175
#define NR_sigtimedwait 421
#define NR_clock_settime 404
#define NR_chmod 15
#define NR_getppid 64
#define NR_munmap 91
#define NR_readlink 85
#define NR_getpgid 132
#define NR_statfs64 266
#define NR_utimensat 412
#define NR_sethostname 74
#define NR_times 43
#define NR_fchmodat 333
int vfork(void) __attribute__((returns_twice));
extern char **environ;
extern char scratch[1920];
/* strings */
size_t strlen(const char *s); int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n); char *strchr(const char *s, int c);
char *strstr(const char *a, const char *b); void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n); void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
u32 num(const char *s, const char **end);	/* 123, 0x7b */
/* buffered output */
void pc(int c); void ps(const char *s); void flush(void);
void pf(const char *fmt, ...);	/* %s %c %d %u %x %% with width, '-', '0' */
int fail(const char *what, long err);	/* "command: what: reason" on standard error; always 1 */
int bad(const char *msg);		/* "command: msg"; always 1 */
int usage(void);			/* from the table of commands, on standard error; always 1 */
extern const char *me;			/* the command's name */
int isfile(int fd); long tofile(int fd, const char *p, u32 n);
extern u8 ofd;				/* where the buffered output goes */
/* Options: letters of `set`, with "x:" for one that takes a value. Returns a bit for each letter, in
 * order; values land in val[]. c and v are left at the operands. */
u32 opts(int *c, char ***v, const char *set, const char **val);
const char *whereis(const char *name, char *b);	/* the path of a command; b has 120 bytes */
int run(char *const *argv);		/* runs a command and waits: its exit status */
char *readall(int fd, u32 *len, u32 *room);	/* a whole file in memory, 0-terminated; NULL without memory */
const char *env(const char *name);
struct termios { u32 i, o, c, l; u8 line, cc[19]; };
int term(int fd, struct termios *t);	/* a terminal for people? A command that ssh runs without -t has a bare line instead */
u32 width(int fd);			/* its columns, 0 when it is none */
/* time */
struct when { int y, mo, d, h, mi, s, wd, yd, off; char zone[8]; };
const char *tzrule(char *buf);		/* the rule in force; buf has 80 bytes */
const char *zone(const char *name, char *buf);
void when(u32 t, const char *rule, struct when *w);
u32 days(int y, int m, int d);		/* since 1970 */
void stamp(const char *fmt, u32 t, const struct when *w);	/* prints, as strftime does */
void nap(u32 ms);
long be_user(u32 uid);			/* becomes this user, with all his groups, for good */
void ownername(u32 id, int group, char *b);	/* the name of a user or a group; b has 16 bytes */
/* control device and small files */
long pico(const char *req, char *reply, u32 max);
#define MAXUDP 200
long datagram(const char *host, u32 port, const void *d, u32 n);
long load(const char *path, char *b, u32 n); int store(const char *path, const char *b, u32 n);
#define KEYREC 96	/* line in /data/etc/ssh_keys: 64 hex digits, a space, 30 characters of comment */
#define NAMELEN 64
extern const char ALL[];	/* a pattern for nextname: hidden names too */
int nextname(const char *dir, const char *pat, const char *prev, char *out);
const char *escape(const char *p, int *ch);	/* what follows a backslash, as in printf */
int fits(const char *pat, const char *s); void globbed(char *pat);	/* * and ? become \1 and \2 */
/* applets */
typedef int (*main_fn)(int, char **);
struct applet { int name, fn; };	/* distances from these fields to "name\0ARGS|what it does" and to the code */
#define APP_NAME(a) ((const char *)&(a)->name + (a)->name)
#define APP_RUN(a) ((main_fn)((const char *)&(a)->fn + (a)->fn))
extern const struct applet applets[];
const struct applet *command(const char *name);
const char *helptext(const struct applet *a, const char **what);
void news_once(void); int sh_main(int, char **); int init_main(int, char **);
struct stat64 { u64 dev; u8 p0[4]; u32 ino_; u32 mode, nlink, uid, gid; u64 rdev; u8 p3[4];
	s64 size; u32 blksize; u64 blocks; u32 at, atn, mt, mtn, ct, ctn; u64 ino; };
struct dirent64 { u64 ino; s64 off; u16 reclen; u8 type; char name[]; };
struct ts { s64 s, ns; };
#define S_IFMT 0170000
#define ISREG(m) (((m) & S_IFMT) == 0100000)
#define BADPTR(p) ((u32)(p) > 0xfffff000u)
#define ISDIR(m) (((m) & S_IFMT) == 0040000)
#define ISLNK(m) (((m) & S_IFMT) == 0120000)
#define ISCHR(m) (((m) & S_IFMT) == 0020000)
#define R32(a) (*(volatile u32 *)(a))
#endif
