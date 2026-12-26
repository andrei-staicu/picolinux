/* cc, picolyne and awk are one program of their own: it needs more memory than the small commands. */
#include "../user/pico.h"
__asm__(".pushsection .rodata.applets,\"a\"\n.balign 4\n.global applets\napplets: .word 9f-., cc_main-., 8f-., cc_main-., 7f-., awk_main-., 0, 0\n"
	"9: .asciz \"cc\", \"[-r] [-o NAME] [-s STACK_KB] [-D NAME=VALUE] FILE.c.. [ARGS]|C compiler; -r also runs the program\"\n8: .asciz \"picolyne\", \"[-o NAME] [FILE.lyne] [ARGS]|runs a PicoLyne program, or makes a command of it; without a file you type at it\"\n7: .asciz \"awk\", \"[-F SEPARATOR] [-v NAME=VALUE] PROGRAM | -f FILE [FILE..]|works on lines and their fields\"\n.popsection\n");
char scratch[1920];	/* the pattern matcher of ../user/text.c works in it */
