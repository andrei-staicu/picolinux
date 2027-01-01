#!/bin/bash
# test/dev/setup.sh [emulator]: makes a new Ubuntu machine ready to build and test. As root. Sources go beside the repository, to ../src.
set -e
D=$(cd "$(dirname "$0")/../.." && pwd); S=$D/../src; mkdir -p "$S"; cd "$S"
if [ "$1" != emulator ]; then
	apt-get update -q; apt-get install -qy gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib cmake ninja-build flex bison bc libssl-dev device-tree-compiler genromfs iputils-ping \
		qemu-user iproute2 procps curl dnsmasq-base sshpass openssh-client openssh-server mosquitto mosquitto-clients mtd-utils nodejs npm mawk clang gcc git python3-pip
	pip install -q --break-system-packages pyte pillow cryptography mcp bsdiff4
	[ -d linux ] || { git clone -q --depth 1 -b v6.12.123 https://github.com/gregkh/linux linux; "$D/apply.sh" "$S/linux"; }
	[ -d pico-sdk ] || { git clone -q --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk pico-sdk; git -C pico-sdk submodule update -q --init --depth 1 lib/tinyusb lib/cyw43-driver lib/lwip; }
fi
if [ ! -d rp2350js ]; then
	git clone -q https://github.com/c1570/rp2350js rp2350js; cd rp2350js; git checkout -q 6b47818825fe058a4d3396522c1a985b2356f920; git apply "$D/test/rp2350js.patch"
	npm install --ignore-scripts --no-audit --no-fund > /dev/null; npm rebuild esbuild > /dev/null; npx tsc
fi
echo "ready: ./build.sh, then test/dev/dev boot"
