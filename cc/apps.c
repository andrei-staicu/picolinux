/* cc and picoline are one program of their own: it needs more memory than the small commands. */
#include "../user/pico.h"
__asm__(".pushsection .rodata.applets,\"a\"\n.balign 4\n.global applets\napplets: .word 9f-., cc_main-., 8f-., cc_main-., 0, 0\n"
	"9: .asciz \"cc\", \"[-r] [-o NAME] [-s STACK_KB] [-D NAME=VALUE] FILE.c.. [ARGS]|C compiler; -r also runs the program\"\n8: .asciz \"picoline\", \"[-o NAME] FILE.pico [ARGS]|runs a Picoline program, or makes a command of it\"\n.popsection\n");
