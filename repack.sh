#!/bin/sh
# userspace-only rebuild
cd "$(dirname "$0")" && user/build.sh >/dev/null 2>&1; python3 tools/mkimage.py build/boot.bin build/pico2w.dtb build/xipImage build/root.romfs build/picolinux | tail -1
