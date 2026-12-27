/* Tries to get at memory that belongs to somebody else: reach HOW ADDRESS. Used by test/protect.sh; kit/picobuild makes it. */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
static unsigned at;
static void forge(int s) { volatile unsigned *p; int i; __asm__("mov %0, sp" : "=r"(p)); (void)s; for (i = 0; i < 260; i++) if (p[i] > (unsigned)p && p[i] - (unsigned)p < 1200) p[i] = at; }	/* every saved stack pointer in the signal's frame */
__attribute__((naked)) static void back(void) { __asm__("mov r7, #119\n svc 0"); }
static int sys3(int n, int a, int b, int c) { register int r7 __asm__("r7") = n, r0 __asm__("r0") = a, r1 __asm__("r1") = b, r2 __asm__("r2") = c, r3 __asm__("r3") = 8; __asm__ volatile("svc 0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3) : "memory"); return r0; }
int main(int c, char **v)
{
	if (c < 3) return 9;
	at = strtoul(v[2], 0, 0);
	switch (v[1][0]) {
	case 'r': printf("read %08x\n", *(volatile unsigned *)at); return 0;
	case 'w': *(volatile unsigned *)at = 0; puts("written"); return 0;
	case 'j': ((void (*)(void))(at | 1))(); return 0;
	case 'i': { int n = read(open("/etc/passwd", 0), (void *)at, 4); return n < 0 ? 3 : (puts("the kernel wrote there"), 0); }	/* into it, by the kernel */
	case 'o': { int n = write(1, (void *)at, 4); return n < 0 ? 3 : (puts("the kernel read there"), 0); }
	case 'p': { int n = open((char *)at, 0); return n == -1 ? 3 : 0; }
	case 's': __asm__ volatile("mov r5, %0\n mov r7, #20\n ldr r0, =0x41414141\n mov r1, r0\n mov r2, r0\n mov r3, r0\n mov r12, r0\n mov lr, r0\n mov sp, r5\n svc 0\n" : : "r"(at) : "r5", "r7"); puts("came back"); return 0;	/* the stack pointer, for the registers that a call saves */
	case 'f': { unsigned a[5] = { (unsigned)forge, 0x04000000, (unsigned)back, 0, 0 }; sys3(174, 10, (int)a, 0); sys3(37, sys3(20, 0, 0, 0), 10, 0); puts("came back"); return 0; }
	} return 9;
}
