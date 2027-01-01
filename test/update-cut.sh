#!/bin/bash
# Cuts the power at random moments while `update` renews the system, then lets the board start again until it is done.
#   test/update-cut.sh OLD.uf2 NEW.up NEW.bin [ROUNDS]      needs mkfs.jffs2 (mtd-utils)
# NEW.up may be a small update from OLD (tools/mkdelta.py): that one is through much faster, SPAN=2500 covers it.
# The board reads all of the file before it writes the first byte, for about ten seconds; SPAN is how many ms the cuts are spread over.
# KEY=64HEXDIGITS puts a key into /etc/pkg.conf: OLD then takes only a NEW.up that is signed with it.
# After every cut the board must end with exactly the new system and with /data as it was. The one exception, by design: a
# cut while the boot stage itself is replaced leaves no first sector, and the chip offers its USB drive.
D=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d); bad=0; export TMPDIR=$T WHOLE=1
mkdir -p $T/d/root; cp "$2" $T/d/new.up; echo keep me > $T/d/root/note; [ -z "$KEY" ] || { mkdir $T/d/etc; echo "key $KEY" > $T/d/etc/pkg.conf; }; mkfs.jffs2 -e 64 -l -n -m none --pad=0x1f0000 -d $T/d -o $T/j
python3 - "$1" $T/j $T/start <<'P'
import struct, sys
u = open(sys.argv[1], 'rb').read(); f = bytearray(b'\xff' * 0x400000)
for i in range(0, len(u), 512):
    a, n = struct.unpack('<II', u[i+12:i+20])
    if a < 0x10200000 and struct.unpack('<I', u[i+28:i+32])[0] == 0xe48bff59: f[a-0x10000000:a-0x10000000+n] = u[i+32:i+32+n]
f[0x200000:] = open(sys.argv[2], 'rb').read(); open(sys.argv[3], 'wb').write(f)
P
printf 'update /data/new.up\n' > $T/go; printf 'cat /root/note\ncat /etc/os-release | head -1\n' > $T/look
state() { python3 - $1 "$2" <<'P'
import sys
f = open(sys.argv[1], 'rb').read(); b = open(sys.argv[2], 'rb').read()
print('new' if f[:len(b)] == b and f[0x7c000:0x7e000] == b'\xff' * 8192 else 'no-boot-sector' if f[:256] == b'\xff' * 256 else 'between')
P
}
for i in $(seq ${4:-8}); do
	F=$T/f; cut=$((RANDOM % ${SPAN:-16000} + 1)); WORD='reboot: Rest' CUT=$cut FLASHIN=$T/start FLASHOUT=$F "$D/run.sh" "$1" $T/go 400 > $T/log 2>&1; how=$(grep -a "power cut" $T/log | tr -d '\r'); mid=$(state $F "$3")
	if [ "$mid" = no-boot-sector ]; then echo "ok   $i: $how: the chip shows its USB drive"; continue; fi
	FLASHIN=$F FLASHOUT=$T/g "$D/run.sh" "$1" $T/look 400 > $T/log2 2>&1; end=$(state $T/g "$3")
	if [ "$end" = new ] && grep -aq "^keep me" $T/log2; then echo "ok   $i: $how: $mid, then $end"; else echo "FAIL $i: $how: $mid, then $end"; bad=1; cp $T/log2 /tmp/updcut.$i; cp $F /tmp/updcut.f$i; fi
done
# a small update is for one system only, so nothing of that can be changed here: without a new boot stage there are no last seconds
[ "$(head -c 8 "$2")" = PICODL01 ] && python3 -c 'import sys; sys.exit(open(sys.argv[1],"rb").read(0x60000) != open(sys.argv[2],"rb").read(0x60000))' $T/start "$3" && { rm -r $T; exit $bad; }
# when both have the same boot stage, nothing of it would be written: then the old one gets a byte of its own behind it
python3 - $T/start "$3" <<'P'
import sys
f = bytearray(open(sys.argv[1], 'rb').read())
if f[:0x60000] == open(sys.argv[2], 'rb').read(0x60000): f[0x5ffff] ^= 1; open(sys.argv[1], 'wb').write(f)
P
# the worst moment: the boot stage's first sector is gone. The chip then waits as a USB drive; a .uf2 by hand brings the system back, and /data was never touched
BOOTCUT=1 FLASHIN=$T/start FLASHOUT=$T/f "$D/run.sh" "$1" $T/go 400 > $T/log 2>&1; mid=$(state $T/f "$3"); WHOLE= FLASHIN=$T/f "$D/run.sh" "$1" $T/look 300 > $T/log2 2>&1
if [ "$mid" = no-boot-sector ] && grep -aq "^keep me" $T/log2; then echo "ok   in the last seconds: $mid; after a .uf2 by hand /data is as it was"; else echo "FAIL in the last seconds: $mid"; bad=1; cp $T/log2 /tmp/updcut.last; fi
rm -r $T; exit $bad
