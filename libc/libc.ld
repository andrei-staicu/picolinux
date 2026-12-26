SECTIONS {
	. = 0x101f0000;
	.text : { KEEP(*(.table)) *(.text*) *(.rodata*) . = ALIGN(4); }
	.data : { *(.data*) *(.bss*) *(COMMON) }
	ASSERT(SIZEOF(.data) == 0, "the library must not have variables")
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
