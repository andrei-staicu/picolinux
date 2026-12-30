#!/bin/sh
# Userspace, library and languages only: the kernel and the boot program stay as they were built last. Two images: with the desktop and without.
set -e
cd "$(dirname "$0")"; export VERSION=$(sed -n 's/^export VERSION=//p' build.sh)
libc/build.sh > /dev/null
for d in -desktop ""; do
	DESKTOP=$d user/build.sh > /dev/null
	python3 tools/mkimage.py build/boot.bin build/pico2w.dtb build/xipImage build/root.romfs build/libc.bin build/picolinux$d build/share.romfs | tail -1
done
