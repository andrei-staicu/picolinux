#!/bin/sh
# Rebuilds everything: build/picolinux.uf2, and build/picolinux-desktop.uf2 with the desktop in it. Needs: LINUX (6.12 tree with apply.sh run) and PICO_SDK_PATH.
set -e
cd "$(dirname "$0")"; P=$PWD; : "${LINUX:=$P/../src/linux}" "${PICO_SDK_PATH:=$P/../src/pico-sdk}"; export PICO_SDK_PATH
export VERSION=1.16
RAM=0x77000 ROOT=0x10155000	# the window for it below is 1 MB: physmap takes powers of two only; the image has room for 0xab000
mkdir -p build
export LOCALVERSION= KBUILD_BUILD_USER=andrei-staicu KBUILD_BUILD_HOST=picolinux
export ARCH=arm CROSS_COMPILE=arm-none-eabi-
fresh() { cmp -s "$1" "$2" || cp --remove-destination "$1" "$2"; }	# the driver may have changed since apply.sh
fresh kernel/rp2350.c "$LINUX/drivers/misc/rp2350.c"; fresh kernel/shm.h "$LINUX/drivers/misc/shm.h"; fresh kernel/folder.c "$LINUX/drivers/misc/folder.c"; fresh kernel/folder.h "$LINUX/drivers/misc/folder.h"; fresh kernel/heap.c "$LINUX/mm/pico_heap.c"
make -s -C "$LINUX" KCONFIG_ALLCONFIG="$P/kernel/config" allnoconfig
make -s -C "$LINUX" -j"$(nproc)" xipImage > build/kernel.log 2>&1 || { grep -E "error|Error|undefined" build/kernel.log | head -20; exit 1; }
cp "$LINUX/arch/arm/boot/xipImage" build/
libc/build.sh
user/build.sh
sed "s/RAMSZ/$RAM/; s/ROOTADDR/10155000/; s/ROOTFS_REG/$ROOT 0x100000/" kernel/pico2w.dts | dtc -q -O dtb -o build/pico2w.dtb
cmake -S boot -B build/boot -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DPICO_NO_PICOTOOL=1 -DCORE1_RAM=0x20077000 -DCORE1_LEN=0x9000 -DNETSIM=${NETSIM:-0} > build/cmake.log 2>&1
ninja -C build/boot > build/ninja.log || { cat build/ninja.log; exit 1; }
grep -A3 'warning:' build/ninja.log || true
arm-none-eabi-objcopy -O binary build/boot/picoboot.elf build/boot.bin
./repack.sh
