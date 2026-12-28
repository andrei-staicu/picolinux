#!/bin/bash
# pkg and tools/mkrepo.py without a network: in a fresh chroot of test/pc.sh, with a wget that copies. pkg.sh ROOT RUN.sh [CUTS]
D=$(cd "$(dirname "$0")/.." && pwd); R=$1; RUN=$2; bad=0; [ ! -e "$R/data/pkg" ] || { echo "$R was used before; make a new one with test/pc.sh"; exit 1; }
W=$(mktemp -d /tmp/pkgXXXX); P=$(mktemp -d "$R/tmp/repoXXXX"); chmod 755 "$P"; N=${P#$R}
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
run() { "$RUN" -c "$1" 2>&1; }
printf '#!/bin/sh\nexec cp "%s/${4#*/repo/}" "$3"\n' "$N" > "$R/data/local/bin/wget"; chmod 755 "$R/data/local/bin/wget"
r() { mkdir -p "$W/in/$1"; printf 'version %s\ntext About %s\n%b' "$2" "$1" "$3" > "$W/in/$1/pkg.txt"; }
make() { python3 "$D/tools/mkrepo.py" build "$W/in" "$P" "$W/secret" > "$W/log" || { cat "$W/log"; bad=1; }; }
K=$(python3 "$D/tools/mkrepo.py" key "$W/secret"); printf 'repo http://x/repo/\n%s\n' "$K" > "$R/etc/pkg.conf"
r one 1.0 'bin one.sh\nfile text share/one/deep/text\nfile old share/one/old\n'; echo 'echo one $(cat /usr/local/share/one/deep/text)' > "$W/in/one/one.sh"; echo hello > "$W/in/one/text"; echo o > "$W/in/one/old"
r two 1.9 'needs one\nbin two.sh as deux\n'; echo 'echo two; one' > "$W/in/two/two.sh"; r far 1.0 'system 99.0\nbin two.sh\n'; cp "$W/in/two/two.sh" "$W/in/far/"; make
ok "nothing without a list" "$(run 'pkg install one')" "pkg: no list of packages yet: pkg update"
ok "update" "$(run 'pkg update')" "3 packages"
ok "search" "$(run 'pkg search ABOUT | wc -l; pkg search two | cut -c1-20')" $'3\ntwo              1.9'
ok "install with what it needs" "$(run 'pkg install two > /dev/null; deux; pkg list | cut -c1-20')" $'two\none hello\none              1.0\ntwo              1.9'
ok "a newer system needed" "$(run 'pkg install far')" "pkg: far needs PicoLinux 99.0 or later"
ok "files" "$(run 'pkg files one')" $'/usr/local/bin/one\n/usr/local/share/one/deep/text\n/usr/local/share/one/old'
ok "a needed one stays" "$(run 'pkg remove one' | head -1)" "pkg: one: is needed by"
r one 1.10 'bin one.sh\nfile text share/one/deep/text\n'; echo news > "$W/in/one/text"; r two 1.10 'needs one\nbin two.sh as deux\n'; sleep 1; make
ok "upgrade" "$(run 'pkg update; pkg upgrade | grep -c installed; deux; ls /usr/local/share/one')" $'3 packages\n2\ntwo\none news\ndeep'
cp "$P/index" "$W/good"; sed -i 's/About one/About 0ne/' "$P/index"; ok "a changed list" "$(run 'pkg update')" "pkg: the signature of the list is wrong; nothing was changed"
python3 "$D/tools/mkrepo.py" key "$W/other" > /dev/null; python3 "$D/tools/mkrepo.py" build "$W/in" "$P" "$W/other" > /dev/null; ok "a list by somebody else" "$(run 'pkg update')" "pkg: the signature of the list is wrong; nothing was changed"
sed "s/^#serial .*/#serial 5/; /^signature/d" "$W/good" > "$W/old"; python3 - "$W/secret" "$W/old" "$P/index" <<'P'
import sys; from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey as K
b = open(sys.argv[2], 'rb').read(); open(sys.argv[3], 'wb').write(b + b'signature ' + K.from_private_bytes(bytes.fromhex(open(sys.argv[1]).read())).sign(b).hex().encode() + b'\n')
P
ok "an old list" "$(run 'pkg update')" "pkg: this list is older than the one that is here; nothing was changed"
ok "removal" "$(run 'pkg remove two one; pkg list; ls /usr/local; ls /usr/local/bin')" $'two removed\none removed\nbin\nwget'
printf x | dd of="$P/one-1.10.tgz" bs=1 seek=60 conv=notrunc 2>/dev/null; ok "a changed package" "$(run 'pkg install one; ls /usr/local/bin' | tail -2)" $'pkg: one: is not what the list says: damaged or changed on the way; not installed\nwget'
make; run 'echo mine > /usr/local/bin/one'; ok "a file of somebody else" "$(run 'pkg update > /dev/null; pkg install one > /dev/null; cat /usr/local/bin/one; ls /data/pkg')" $'pkg: /data/local/bin/one: exists and belongs to somebody else (--force replaces it)\nmine\ndb\nindex'
ok "--force" "$(run 'pkg install --force one | tail -1; one')" $'one 1.10 installed\none news'
ok "a package from a file" "$(run "pkg remove one; pkg install $N/one-1.10.tgz; pkg remove one")" $'one removed\none 1.10 installed\none removed'
# a new version of the system, given by hand: with a key in /etc/pkg.conf it has to be signed
python3 - "$P/x.up" <<'X'
import hashlib, os, struct, sys; b = os.urandom(5000); open(sys.argv[1], 'wb').write(b'PICOUP01' + b'9.9'.ljust(16, b'\0') + struct.pack('<4I', 0, 0, 0, 0) + hashlib.sha256(b).digest() + b)
X
no="not signed with the key in /etc/pkg.conf
update: $N/x.up: nothing was changed; -f installs it in spite of that"; up() { run "update $N/x.up" | sed 's/.*file has 9.9, //'; }
ok "a system without a signature" "$(up)" "$no"; [ "$(run "update -f $N/x.up" | grep -c 'in spite')" = 0 ]; ok "forced" $? 0
sed -i 's/^key/#key/' "$R/etc/pkg.conf"; ok "without a key it may pass" "$(run "update -n $N/x.up" | grep -c 'no key in')" 1; sed -i 's/^#key/key/' "$R/etc/pkg.conf"
python3 "$D/tools/mkrepo.py" sign "$W/other" "$P/x.up" > /dev/null; ok "signed by somebody else" "$(up)" "$no"
python3 "$D/tools/mkrepo.py" sign "$W/secret" "$P/x.up" > /dev/null; ok "signed" "$(run "update -n $N/x.up" | sed 's/.*9.9, //')" "signed with the key in /etc/pkg.conf"; cp "$P/x.up" "$W/x.up"
python3 - "$P/x.up" <<'X'
import hashlib, sys; d = bytearray(open(sys.argv[1], 'rb').read()); d[3000] ^= 1; d[40:72] = hashlib.sha256(d[72:]).digest(); open(sys.argv[1], 'wb').write(d)
X
ok "changed after that, with the right sum" "$(up)" "$no"
cp "$W/x.up" "$P/x.up"; printf 8 | dd of="$P/x.up" bs=1 seek=8 conv=notrunc 2>/dev/null; ok "another number for the version" "$(run "update $N/x.up" | grep -c 'in spite')" 1
cp "$W/x.up" "$P/x.up"; printf xx | dd of="$P/x.up" bs=1 seek=4000 conv=notrunc 2>/dev/null; ok "damaged" "$(run "update $N/x.up")" "update: $N/x.up: damaged on the way; nothing was changed"
sed -i 's/^key .*/key 12/' "$R/etc/pkg.conf"; cp "$W/x.up" "$P/x.up"; ok "a key that is none" "$(up)" "$no"; printf 'repo http://x/repo/\n%s\n' "$K" > "$R/etc/pkg.conf"
# the power goes at any moment: afterwards the package is there completely or not at all
r big 1.0 "bin a.sh\n$(for i in 1 2 3 4 5 6 7 8 9; do printf 'file t%s share/big/d%s/t%s\\n' $i $i $i; done)"; echo 'cat /usr/local/share/big/*/*' > "$W/in/big/a.sh"; for i in 1 2 3 4 5 6 7 8 9; do echo $i > "$W/in/big/t$i"; done; make; run 'pkg update' > /dev/null
yes=0; no=0; for i in $(seq ${3:-40}); do
	setsid "$RUN" -c 'pkg install big > /dev/null' 2> /dev/null & J=$!; sleep $(python3 -c "import random; print(random.random() ** 2 * .3)"); kill -9 -- -$J 2>/dev/null; wait $J 2>/dev/null
	l=$(run 'pkg list'); n=$(run 'a' | tr -d '\n'); left=$(ls "$R/data/pkg" | tr '\n' ' ')
	if [[ $l == *big* && $n == 123456789 ]]; then yes=$((yes+1)); elif [[ $l != *big* && $n != *[0-9]* && ! -e $R/data/local/share ]]; then no=$((no+1)); else ok "power cut $i" "$l/$n" whole; fi
	[ "$left" = "db index " ] || ok "nothing left behind" "$left" "db index "; run 'pkg remove big' > /dev/null 2>&1
done 2>/dev/null; echo "$yes installed, $no not"; exit $bad
