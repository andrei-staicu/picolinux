# PicoLinux 1.1

Linux 6.12 nativ pe Raspberry Pi Pico 2 W, fara PSRAM, fara card SD, fara emulator pe placa.

## Instalare (Mac)
1. Tine apasat BOOTSEL, conecteaza placa prin USB, da-i drumul. Apare discul `RP2350`.
2. Trage `picolinux.uf2` pe disc. Placa reporneste singura.
3. In Terminal: `screen /dev/cu.usbmodem*` si apasa Enter. Iesire: Ctrl-A, K, Y.

Scrie `help` pentru comenzi. Poze: `python3 mac/send.py poza.jpg`, apoi `img /tmp/poza.pgm blur edges`.
## Wi-Fi si SSH (retea de 2,4 GHz)
    wifi scan
    wifi join NumeRetea        # cere parola, o salveaza in /data/etc/wifi si se reconecteaza singur
    passwd                     # parola SSH; pana nu o setezi, SSH e oprit
De pe orice calculator din aceeasi retea (orice nume de utilizator merge, maximum 2 sesiuni):
    ssh pico@pico.local
    ssh pico@pico.local 'img /etc/moon.pgm edges'
    ssh pico@pico.local 'rx /data/f 1234' < f      # trimite un fisier de 1234 octeti
Cine stie parola are control total asupra placii. Nu deschide portul 22 spre internet.
`/data` (2 MB, in flash) se pastreaza la repornire si la actualizarea sistemului. `/data/boot.sh`, daca exista, ruleaza la pornire.

Revenire la modul disc: `reboot bootsel`. Continutul din `/tmp` sta in RAM si se pierde la repornire.

## Cum incape
| Unde | Ce |
|---|---|
| flash 0x10000000, 327 KB | boot, Wi-Fi, SSH + firmware-ul cipului radio (Raspberry Pi SDK) |
| flash 0x1007f000 | device tree |
| flash 0x10080000, 791 KB | kernel, executat direct din flash (XIP) |
| flash 0x10180000, 46 KB | sistem de fisiere romfs, programele ruleaza tot din flash |
| flash 0x10200000, 2 MB | `/data` (jffs2) |
| RAM 472 KB | Linux, pe nucleul 0 |
| RAM 40 KB + 8 KB | nucleul 1: USB, Wi-Fi, TCP/IP (lwIP), SSH, scrierea in flash |

- `kernel/`: driverele RP2350 (timer, consola, LED, reboot), configuratia, `linux-6.12.123.patch` (taieri de RAM)
- `boot/`: etapa de boot, puntea USB, reteaua (`net.c`) si serverul SSH (`ssh.c`, scris de la zero; criptografia de baza: Monocypher, `boot/crypto`)
- `user/`: init, shell si utilitare scrise de la zero, fara libc
- `tools/`: convertorul ELF -> bFLT si generatorul UF2
- `test/`: serverul SSH pe PC (`ssh_host.c`, `ssh_fuzz.c`), retea simulata (`net-test.sh`), rularea UF2-ului in emulatorul rp2350js (cu `rp2350js.patch`, corectii pentru Cortex-M33)

## Recompilare (Linux)
Pachete: gcc-arm-none-eabi, cmake, ninja-build, flex, bison, bc, device-tree-compiler, genromfs.

    git clone --depth 1 -b v6.12.123 https://github.com/gregkh/linux ../src/linux
    git clone --depth 1 -b 2.3.1 https://github.com/raspberrypi/pico-sdk ../src/pico-sdk
    (cd ../src/pico-sdk && git submodule update --init lib/tinyusb lib/cyw43-driver lib/lwip)
    ./apply.sh ../src/linux && ./build.sh        # rezultat: build/picolinux.uf2

Licenta: kernelul si modificarile lui, GPL-2.0. pico-sdk si lwIP BSD-3, Monocypher BSD-2/CC0. Firmware-ul CYW43 are licenta proprie (vezi pico-sdk/lib/cyw43-driver).
