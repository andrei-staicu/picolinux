/* /bin/init is a separate, smaller program: it never exits, so its RAM matters most. */
#include "pico.h"
__asm__(".pushsection .rodata.applets,\"a\"\n.balign 4\n.global applets\napplets: .word 9f-., init_main-., 0, 0\n9: .asciz \"init\"\n.popsection\n");
