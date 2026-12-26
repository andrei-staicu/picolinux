ENTRY(_start)
SECTIONS {
	. = 0;
	.text : { KEEP(*(.start)) *(.text .text.*) *(.rodata .rodata.*) *(.eh_frame*) . = ALIGN(32); }
	.data : { __ctors = .; KEEP(*(SORT(.preinit_array*))) KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*))) KEEP(*(.init_array)) __ctors_end = .; LONG(0) *(.data .data.*) *(.got*) . = ALIGN(4); }
	.bss : { *(.state) *(.bss .bss.*) *(COMMON) . = ALIGN(4); }
	__exidx_start = 0; __exidx_end = 0;
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) *(.fini_array*) *(.rel*) }
}
