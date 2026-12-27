ENTRY(_start)
SECTIONS {
	. = 0;
	/* constants before the code, see user/user.ld */
	.text : { KEEP(*(.start)) *(.rodata .rodata.*) *(.eh_frame*) *(.text .text.*) . = ALIGN(32); }
	.data : { __ctors = .; KEEP(*(SORT(.preinit_array*))) KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*))) KEEP(*(.init_array)) __ctors_end = .; LONG(0) *(.data .data.*) *(.got*) . = ALIGN(4); }
	.bss : { *(.state) *(.bss .bss.*) *(COMMON) . = ALIGN(4); }
	__exidx_start = 0; __exidx_end = 0;
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) *(.fini_array*) *(.rel*) }
}
