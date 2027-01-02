#!/bin/sh
# Builds the userspace binary and the ROM filesystem.
set -e
cd "$(dirname "$0")"; O=../build; R=$O/root; S=$R/usr/share; mkdir -p $O; rm -rf $R; mkdir -p $R/bin $R/dev $R/proc $R/tmp $R/etc $R/root $R/data $R/mnt $R/home $S
CF="-mcpu=cortex-m33 -mthumb -mfloat-abi=soft -Os -ffreestanding -fno-builtin -nostdlib -Wall -Wno-misleading-indentation -Wno-dangling-pointer -Wno-dangling-else -fomit-frame-pointer -DVERSION=\"$VERSION\"
 -fpic -msingle-pic-base -mpic-register=r10 -mno-pic-data-is-text-relative -ffunction-sections -fno-merge-constants -fsection-anchors -fno-tree-loop-distribute-patterns -fno-optimize-sibling-calls"
link() { # NAME STACK SOURCES..
	n=$1; st=$2; shift 2
	arm-none-eabi-gcc $CF -I. -Wl,--gc-sections,--emit-relocs,-z,max-page-size=4,--no-warn-rwx-segments -T user.ld -o $O/$n.elf start.S lib.c ctl.c "$@" -lgcc
	python3 ../tools/mkflat.py $O/$n.elf $R/bin/$n $st; chmod 755 $R/bin/$n
}
# data + bss + stack + arguments must stay under 8 KB, or every process takes 12
link sh 3584 tools.c sh.c files.c text.c system.c less.c img.c net.c tls.c edit.c pack.c sftp.c pkg.c daemon.c session.c usual.c mcp.c ../boot/crypto/monocypher.c ../boot/crypto/monocypher-ed25519.c
link init 2400 initapp.c init.c
link cc 16384 -DAPPS -I../picolyne/src ../cc/apps.c ../picolyne/src/gen.c ../cc/c.c ../picolyne/src/picolyne.c ../cc/awk.c text.c; ln $R/bin/cc $R/bin/picolyne; ln $R/bin/cc $R/bin/awk
link weblyne 5120 web/weblyne.c; ln $R/bin/weblyne $R/bin/view	# the browser; curl fetches for it
[ -z "$DESKTOP" ] || link desktop 3200 desk/*.c	# the desktop: a program of its own, nothing of it is in memory while it does not run; the deepest calls take 1.9 KB
mkdir -p $R/usr/include $R/usr/lib; cp -r ../libc/include/* $R/usr/include/; cp $O/libc.names $R/usr/lib/
for a in $(grep -o 'A("[^"]*", [a-z0-9_]*_main' tools.c | grep -v ', other_main' | sed 's/A("\([^"]*\)".*/\1/'); do [ "$a" = sh ] || ln "$R/bin/sh" "$R/bin/$a"; done
for a in bin/*; do cp $a $R/bin/; chmod 755 $R/$a; done		# scripts that are commands
cp -r etc share/* $S/; cp ../picolyne/examples/* $S/examples/; mkdir -p $S/lyne; for f in ../picolyne/lib/[!s]*.lyne; do sed '/^#/!{s/  *# .*//;s/    /  /g}' $f > $S/lyne/$(basename $f); done; sed -i "s/@VERSION@/$VERSION/" $S/os-release; chmod 755 $S/examples/*.sh $S/etc/rc.local
if [ "$DESKTOP" ]; then cat man.txt; else sed '/^= desktop /,/^= /{/^= desktop /d;/^= /!d}' man.txt; fi | gzip -9nc > $S/man.gz; gzip -9nc index.html > $S/index.html.gz
for f in $S/etc/* $S/os-release; do ln $f $R/etc/; done	# used only when /data cannot be mounted
mkdir -p $R/var/spool; ln -s tmp $R/run; for d in log run tmp; do ln -s /tmp $R/var/$d; done; ln -s /root/www $R/var/www; ln -s /etc $R/var/spool/cron	# where other systems have them
ln -s bin $R/sbin; ln -s ../bin $R/usr/bin; ln -s ../bin $R/usr/sbin; ln -s /data/local $R/usr/local
for n in console,c,5,1 tty,c,5,0 hvc0,c,229,0 null,c,1,3 zero,c,1,5 urandom,c,1,9 random,c,1,8 kmsg,c,1,11 pico,c,10,240 folder,c,10,241 hvc1,c,229,1 hvc2,c,229,2 hvc3,c,229,3 hvc4,c,229,4 hvc5,c,229,5 hvc6,c,229,6 hvc7,c,229,7 hvc8,c,229,8 ptyp0,c,2,0 ptyp1,c,2,1 ptyp2,c,2,2 ptyp3,c,2,3 ttyp0,c,3,0 ttyp1,c,3,1 ttyp2,c,3,2 ttyp3,c,3,3; do : > "$R/dev/@$n"; done
# /usr/share lies in a file system of its own, in the flash between the boot stage and the kernel; init mounts it
rm -rf $O/share; mv $S $O/share; mkdir $S; for f in $O/share/etc/* $O/share/os-release; do rm -f $R/etc/$(basename $f); cp $f $R/etc/; done
genromfs -a 32 -d $O/share -f $O/share.romfs -V share; genromfs -a 32 -d $R -f $O/root.romfs -V picolinux
ls -l $O/root.romfs $O/share.romfs
