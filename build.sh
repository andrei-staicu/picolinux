#!/bin/sh
# Rebuilds everything. Needs: LINUX (6.12 tree with apply.sh run) and PICO_SDK_PATH.
set -e
cd "$(dirname "$0")"; P=$PWD; : "${LINUX:=$P/../src/linux}" "${PICO_SDK_PATH:=$P/../src/pico-sdk}"; export PICO_SDK_PATH
export VERSION=1.7
RAM=0x75000 ROOT=0x10170000	# the window for it below is 1 MB: physmap takes powers of two only; the image has room for 0x90000
mkdir -p build
export LOCALVERSION= KBUILD_BUILD_USER=picolinux KBUILD_BUILD_HOST=pico
export ARCH=arm CROSS_COMPILE=arm-none-eabi-
cmp -s kernel/rp2350.c "$LINUX/drivers/misc/rp2350.c" || cp kernel/rp2350.c "$LINUX/drivers/misc/"	# the driver may have changed since apply.sh
cmp -s kernel/shm.h "$LINUX/drivers/misc/shm.h" || cp kernel/shm.h "$LINUX/drivers/misc/"
cmp -s kernel/heap.c "$LINUX/mm/pico_heap.c" || cp kernel/heap.c "$LINUX/mm/pico_heap.c"
make -s -C "$LINUX" KCONFIG_ALLCONFIG="$P/kernel/config" allnoconfig
make -s -C "$LINUX" -j"$(nproc)" xipImage > build/kernel.log 2>&1 || { grep -E "error|Error|undefined" build/kernel.log | head -20; exit 1; }
cp "$LINUX/arch/arm/boot/xipImage" build/
libc/build.sh
user/build.sh
sed "s/RAMSZ/$RAM/; s/ROOTADDR/10170000/; s/ROOTFS_REG/$ROOT 0x100000/" kernel/pico2w.dts | dtc -q -O dtb -o build/pico2w.dtb
cmake -S boot -B build/boot -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DPICO_NO_PICOTOOL=1 -DCORE1_RAM=0x20075000 -DCORE1_LEN=0xb000 -DNETSIM=${NETSIM:-0} > build/cmake.log 2>&1
ninja -C build/boot > build/ninja.log || { cat build/ninja.log; exit 1; }
arm-none-eabi-objcopy -O binary build/boot/picoboot.elf build/boot.bin
python3 tools/mkimage.py build/boot.bin build/pico2w.dtb build/xipImage build/root.romfs build/libc.bin build/picolinux
