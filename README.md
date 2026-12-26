# PicoLinux

Linux 6.12 running natively on a stock Raspberry Pi Pico 2 W: 520 KB of RAM, 4 MB of flash, one USB cable. No PSRAM, no SD card, nothing soldered on, and no emulator on the board: the kernel is ordinary ARM code executed in place from flash on the RP2350's Cortex-M33.

It has a shell, Wi-Fi, an SSH server, permanent storage, image processing, a small neural network that reads handwritten digits, and a web page to try them from a phone. About 190 of Linux's 408 KB are free once the shell is up.

> **Status: 1.2, not yet run on real hardware.** The released image is tested in an emulator that executes the real boot ROM, both cores and USB, and the network side is tested with a real OpenSSH client and a real browser over a simulated network. The radio itself has not been tested.

## Install (macOS shown)
1. Hold BOOTSEL, plug the board in, let go. A drive called `RP2350` appears.
2. Copy `picolinux.uf2` to it. The board restarts by itself.
3. In Terminal: `screen /dev/cu.usbmodem*`, then press Enter. To leave: Ctrl-A, K, Y.

`help` lists the commands. `reboot bootsel` brings the USB drive back.

## Wi-Fi, SSH and the web page
The radio is 2.4 GHz only.

    wifi scan
    wifi join NetworkName      # asks for the password, remembers it, reconnects by itself
    passwd                     # sets the SSH password; SSH stays off until you do
    web on                     # starts the page at http://pico.local; off by default

From any computer on the same network (any user name works, two sessions at a time):

    ssh pico@pico.local
    ssh pico@pico.local 'img /etc/moon.pgm edges'
    ssh pico@pico.local 'rx /data/file 1234' < file      # sends a file of 1234 bytes

Whoever knows the SSH password controls the board completely, and the web page has no password at all: it offers only the board's status, the LED, the photo filters and the digit reader. Do not forward either port to the internet.

## Things to try
    img /etc/moon.pgm blur edges          # filters, drawn in the terminal
    digit photo.pgm                       # reads one handwritten digit
    while true; do temp; sleep 1; done
    sh /etc/blink.sh
    gpio 15 1; adc 0
    crash; crash stack; dmesg             # broken programs die alone

`python3 mac/send.py picture.jpg` sends a picture over USB. `/data` (2 MB of flash) survives restarts and updates; `/data/boot.sh`, if present, runs at every start. `/tmp` is in RAM.

## How it fits
| Where | What |
|---|---|
| flash 0x10000000, 331 KB | boot stage, USB, Wi-Fi, TCP/IP, SSH, radio firmware |
| flash 0x1007f000 | device tree |
| flash 0x10080000, 771 KB | kernel, executed in place |
| flash 0x10180000, 67 KB | read-only root file system; programs also run straight from flash |
| flash 0x10200000, 2 MB | `/data` (jffs2) |
| RAM, 472 KB | Linux, on core 0 |
| RAM, 40 KB + 8 KB | core 1: USB, Wi-Fi, lwIP, SSH, HTTP, flash writes |

Linux owns core 0. Core 1 never runs Linux: it is the "network and USB card", reached through a mailbox in shared RAM and an inter-core interrupt. It also writes the flash, because nothing can execute from flash during a write.

A stock kernel does not fit in this much RAM. `kernel/linux-6.12.123.patch` is mostly removals: 4 KB kernel stacks, one worker pool, one system queue, no reclaim, softirq or jffs2 threads, small hash tables, a console driver of its own, and devices nobody can see are not created. That took free memory from 100 KB to about 190 KB.

When something breaks:
- a program that touches bad memory, jumps nowhere or overflows its stack gets a signal; the rest keeps running (stack overflows are caught by the M33's stack limit register, since there is no MMU)
- a kernel fault restarts the board, and `dmesg` then shows where it happened
- each core watches the other through the hardware watchdog, so a hang ends in a restart after 8 seconds

## Source
- `kernel/`: RP2350 driver (timer, terminals, flash, faults, restart), configuration, patch
- `boot/`: boot stage and core 1: USB bridge, `net.c`, and `ssh.c`, an SSH server written from scratch on top of Monocypher (`boot/crypto`)
- `user/`: init, shell and tools, written from scratch without a C library; `digit.c` and the web page
- `tools/`: ELF to bFLT converter, UF2 writer, trainer for the digit network
- `test/`: emulator runner, simulated network, SSH fuzzer, digit accuracy test

## Build (Linux)
Packages: gcc-arm-none-eabi, cmake, ninja-build, flex, bison, bc, device-tree-compiler, genromfs.

    git clone --depth 1 -b v6.12.123 https://github.com/gregkh/linux ../src/linux
    git clone --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk ../src/pico-sdk
    (cd ../src/pico-sdk && git submodule update --init lib/tinyusb lib/cyw43-driver lib/lwip)
    ./apply.sh ../src/linux && ./build.sh        # result: build/picolinux.uf2

Tests need [rp2350js](https://github.com/c1570/rp2350js) with `test/rp2350js.patch` applied:

    test/run.sh build/picolinux.uf2 commands.txt
    NETSIM=1 ./build.sh && test/net-up.sh && test/net-test.sh build/picolinux.uf2      # root, dnsmasq, sshpass

The digit network has 11,274 weights of 8 bits. It gets 99.3% of the 10,000 MNIST test images right, and 99.1% when they are redrawn at another size and go through the cropping and centering that real pictures need (95.6% for a very thin pen).

## Related work
- [pi-pico2-linux](https://github.com/Mr-Bossman/pi-pico2-linux) by Jesse Taube: the first native Linux on the RP2350 (RISC-V cores, 2024), needs external PSRAM
- [rp2350-native-linux](https://github.com/jvanderberg/rp2350-native-linux): Linux 6.12 on the Cortex-M33 with Wi-Fi and SSH, needs 8 MB of PSRAM and 16 MB of flash
- [pico-rv32ima](https://github.com/tvlad1234/pico-rv32ima): Linux inside a RISC-V emulator on a Pico, needs external RAM

## Licenses of the parts
Linux and the changes to it: GPL-2.0. pico-sdk and lwIP: BSD-3-Clause. Monocypher: BSD-2-Clause or CC0. The CYW43 radio firmware has its own license, see `lib/cyw43-driver` in pico-sdk. The digit network was trained on MNIST (Yann LeCun, Corinna Cortes).
