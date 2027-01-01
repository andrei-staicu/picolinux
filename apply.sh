#!/bin/sh
# apply.sh LINUX_TREE: adds PicoLinux support to a clean 6.12.123 tree
set -e
P=$(cd "$(dirname "$0")" && pwd); cd "$1"
git apply "$P/kernel/linux-6.12.123.patch"
cp "$P/kernel/rp2350.c" "$P/kernel/shm.h" "$P/kernel/folder.c" "$P/kernel/folder.h" drivers/misc/
cp "$P/kernel/heap.c" mm/pico_heap.c
