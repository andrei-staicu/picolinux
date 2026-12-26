ENTRY(_start)
SECTIONS {
	. = 0;
	.text : { *(.text.start) KEEP(*(.rodata.applets)) *(.text*) *(.rodata*) . = ALIGN(32); }
	__etext = .;
	.data : { *(.got) *(.got.plt) LONG(0xffffffff) *(.data.rel*) *(.data*) . = ALIGN(4); __edata = .; }
	.bss : { *(.bss*) *(COMMON) . = ALIGN(4); __ebss = .; }
	/DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
