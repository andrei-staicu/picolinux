#!/bin/sh
# Builds the userspace binary and the ROM filesystem.
set -e
cd "$(dirname "$0")"; O=../build; R=$O/root; mkdir -p $O; rm -rf $R; mkdir -p $R/bin $R/dev $R/proc $R/tmp $R/etc $R/data
CF="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Os -ffreestanding -fno-builtin -nostdlib -Wall -fomit-frame-pointer
 -fpic -msingle-pic-base -mpic-register=r10 -mno-pic-data-is-text-relative -ffunction-sections -fno-merge-constants -fsection-anchors -fno-tree-loop-distribute-patterns -fno-optimize-sibling-calls"
link() { # NAME STACK SOURCES..
	n=$1; st=$2; shift 2
	arm-none-eabi-gcc $CF -Wl,--gc-sections,--emit-relocs,-z,max-page-size=4,--no-warn-rwx-segments -T user.ld -o $O/$n.elf start.S lib.c ctl.c "$@" -lgcc
	python3 ../tools/mkflat.py $O/$n.elf $R/bin/$n $st; chmod 755 $R/bin/$n
}
# data + bss + stack + arguments must stay under 8 KB, or every process takes 12
link sh 3584 tools.c sh.c img.c net.c edit.c
link init 2400 initapp.c init.c
for a in $(grep -o 'A("[^"]*", [a-z0-9]*_main' tools.c | sed 's/A("\([^"]*\)".*/\1/'); do [ "$a" = sh ] || ln "$R/bin/sh" "$R/bin/$a"; done
gzip -9nc index.html > $R/etc/index.html.gz; cp moon.pgm $R/etc/moon.pgm; cp profile $R/etc/profile; cp blink.sh $R/etc/blink.sh; chmod 755 $R/etc/blink.sh
for n in console,c,5,1 hvc0,c,229,0 null,c,1,3 zero,c,1,5 urandom,c,1,9 kmsg,c,1,11 pico,c,10,240 hvc1,c,229,1 hvc2,c,229,2; do : > "$R/dev/@$n"; done
genromfs -a 32 -d $R -f $O/root.romfs -V picolinux
ls -l $O/root.romfs
