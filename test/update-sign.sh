#!/bin/bash
# A board with a key in /etc/pkg.conf, and new versions given by hand: which ones does it take?
#   test/update-sign.sh OLD.uf2 NEW.up NEW.bin      as update-cut.sh: the file lies in /data already; needs mkfs.jffs2 (mtd-utils)
D=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d); bad=0; export TMPDIR=$T WHOLE=1; K=$(python3 "$D/../tools/mkrepo.py" key $T/k); python3 "$D/../tools/mkrepo.py" key $T/other > /dev/null
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
python3 - "$2" $T/plain <<'P'
import hashlib, sys; d = open(sys.argv[1], 'rb').read(); b = d[72:-72] if d[-72:-64] == b'PICOSIG1' else d[72:]; open(sys.argv[2], 'wb').write(d[:40] + hashlib.sha256(b).digest() + b)
P
for f in signed foreign; do cp $T/plain $T/$f; done; python3 "$D/../tools/mkrepo.py" sign $T/k $T/signed > /dev/null; python3 "$D/../tools/mkrepo.py" sign $T/other $T/foreign > /dev/null; cp $T/plain $T/forced
python3 - $T/signed $T/changed <<'P'
import hashlib, sys; d = bytearray(open(sys.argv[1], 'rb').read()); d[500000] ^= 1; d[40:72] = hashlib.sha256(d[72:]).digest(); open(sys.argv[2], 'wb').write(d)
P
for f in plain foreign changed forced signed; do
	rm -rf $T/d; mkdir -p $T/d/root $T/d/etc; echo "$K" > $T/d/etc/pkg.conf; echo keep me > $T/d/root/note; cp $T/$f $T/d/new.up; mkfs.jffs2 -e 64 -l -n -m none --pad=0x1f0000 -d $T/d -o $T/j
	python3 - "$1" $T/j $T/start <<'P'
import struct, sys
u = open(sys.argv[1], 'rb').read(); f = bytearray(b'\xff' * 0x400000)
for i in range(0, len(u), 512):
    a, n = struct.unpack('<II', u[i+12:i+20])
    if a < 0x10200000 and struct.unpack('<I', u[i+28:i+32])[0] == 0xe48bff59: f[a-0x10000000:a-0x10000000+n] = u[i+32:i+32+n]
f[0x200000:] = open(sys.argv[2], 'rb').read(); open(sys.argv[3], 'wb').write(f)
P
	o=; [ $f != forced ] || o=-f; printf 'update %s /data/new.up\ncat /root/note\n' "$o" > $T/go; FLASHIN=$T/start FLASHOUT=$T/f timeout 420 "$D/run.sh" "$1" $T/go 400 > $T/log 2>&1
	s=$(python3 - $T/f "$3" $T/start <<'P'
import sys
f, b, o = (open(x, 'rb').read() for x in sys.argv[1:]); r = f[0x7c000:0x7e000] == b'\xff' * 8192
print('new' if r and f[:len(b)] == b else 'old' if r and f[:0x200000] == o[:0x200000] else 'between')
P
); case $f in forced|signed) want=new;; *) want=old;; esac; no=$(grep -ac 'nothing was changed; -f' $T/log)
	[ $want = new ] && ok "$f: installed" "$s $no" "new 0" || ok "$f: refused, the flash is as it was" "$s $no $(grep -ac '^keep me' $T/log)" "old 1 1"
	[ $bad = 0 ] || cp $T/log /tmp/updsign.$f
done
rm -r $T; exit $bad
