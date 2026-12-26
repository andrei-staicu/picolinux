#!/bin/bash
# The TLS client against servers and certificates of every kind (tls_test.py): tls.sh ROOT, the directory of test/pc.sh
set -e; D=$(cd "$(dirname "$0")/.." && pwd); O=$1
echo 'void flush(void); extern char **environ; int run_main(int, char **); int go(int c, char **v, char **e) { int r; environ = e; r = run_main(c, v); flush(); return r; }' > "$O/go.c"; sed 's/bl  cmain/bl  go/' "$O/start.S" > "$O/gostart.S"
arm-none-eabi-gcc -march=armv7-a -mthumb -mfloat-abi=soft -Os -ffreestanding -fno-builtin -nostdlib -static -w -DVERSION='"t"' -ffunction-sections -Wl,--gc-sections,-Ttext=0x10000,-z,muldefs -I"$D/user" \
	-o "$O/tls_host" "$O/gostart.S" "$O/go.c" "$O/exec.c" "$D/test/tls_host.c" "$D"/user/{lib,ctl,text}.c "$D"/boot/crypto/monocypher{,-ed25519}.c -lgcc
exec python3 "$D/test/tls_test.py" "$O/tls_host"
