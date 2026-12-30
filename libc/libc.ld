SECTIONS {
	. = 0x10148000;
	.text : { KEEP(*(.table)) *(.text*) *(.rodata*) *libm.a:*(.data*)	/* constants that older compilers (12.2) left writable */
		. = ALIGN(4); }
	.data : { *(.data*) *(.bss*) *(COMMON) }
	ASSERT(SIZEOF(.data) == 0, "the library must not have variables")
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
