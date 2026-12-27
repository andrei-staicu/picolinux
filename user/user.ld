ENTRY(_start)
SECTIONS {
	. = 0;
	/* The texts come before the code: the compiler reaches them from a point that may lie behind the last one, and the
	 * loader takes an address behind the code for one in the data. mkflat.py checks it. */
	.text : { *(.text.start) KEEP(*(.rodata.applets)) *(.rodata*) *(.text*) . = ALIGN(32); }
	__etext = .;
	.data : { *(.got) *(.got.plt) LONG(0xffffffff) *(.data.rel*) *(.data*) . = ALIGN(4); __edata = .; }
	.bss : { *(.bss*) *(COMMON) . = ALIGN(4); __ebss = .; }
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
