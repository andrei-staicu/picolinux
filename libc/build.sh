#!/bin/sh
# Builds the library for its fixed place in flash, and the list of names for cc.
set -e
cd "$(dirname "$0")"; O=../build; mkdir -p $O
{ echo '	.syntax unified'; echo '	.section .table,"a"'; echo '	.word 0x4342494c, 1	@ "LIBC", version'; grep -v '^#' libc.def | while read n f; do echo "	.word $f"; done; echo '	.word 0'; } > $O/table.S
arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -Os -ffreestanding -fno-builtin -nostdlib -fomit-frame-pointer -ffixed-r9 -ffixed-r10 -ffixed-r11 -ffunction-sections -fno-tree-loop-distribute-patterns -Wall -Wno-misleading-indentation \
	-Wl,--gc-sections,--no-warn-rwx-segments -T libc.ld -o $O/libc.elf $O/table.S libc.c -lm -lgcc
arm-none-eabi-objcopy -O binary $O/libc.elf $O/libc.bin
grep -v '^#' libc.def | cut -d' ' -f1 > $O/libc.names; { echo 'enum {'; sed 's/.*/LIB_&,/' $O/libc.names; echo '};'; } > $O/libcidx.h; arm-none-eabi-size $O/libc.elf | tail -1
