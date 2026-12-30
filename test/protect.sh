#!/bin/bash
# protect.sh ADDRESS: programs that try to reach the kernel, core 1 and other programs, on a running board; it has to refuse each and go on
cd "$(dirname "$0")/.."; T=$(mktemp -d); bad=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$1"
python3 kit/picobuild test/c/reach.c -o $T/reach > /dev/null || exit 1; timeout 60 $S 'cat > /tmp/reach; chmod +x /tmp/reach' < $T/reach
all="0x20000200 0x20003000 0x20010000 0x20040000 0x20077100 0x2007fff0 0x20080100 0x20081f00 0x10200000 0x90000000 0x4"
out=$(timeout 300 $S "for h in r w j i o p s f; do for a in $all; do /tmp/reach \$h \$a > /tmp/o 2>&1; echo \"\$h \$a \$? \$(wc -c < /tmp/o)\"; done; done")
for h in r w j i o p s f; do case $h in i|o|p) want=3;; *) want=139;; esac; ok "$h, $(echo $all | wc -w) places" "$(echo "$out" | awk -v h=$h '$1 == h { print $3 }' | sort | uniq -c | xargs)" "$(echo $all | wc -w) $want"; done
ok "flash cannot be written" "$(timeout 60 $S '/tmp/reach w 0x10155000 > /dev/null 2>&1; echo $?; /tmp/reach i 0x10155000; echo $?' | grep -v Segm | xargs)" "139 3"
ok "flash can be read" "$(timeout 60 $S '/tmp/reach r 0x10155000')" "read 6d6f722d"
ok "a new program does not inherit the mailbox" "$(timeout 60 $S 'service > /dev/null; /tmp/reach r 0x20080000 > /dev/null 2>&1; echo $?' | grep -v Segm)" 139
python3 kit/picobuild test/c/remap.c -o $T/remap > /dev/null || exit 1; timeout 60 $S 'cat > /tmp/remap; chmod +x /tmp/remap' < $T/remap
ok "memory that was given back is out of reach" "$(timeout 200 $S 'for m in w f l s n t; do for x in "" write; do /tmp/remap $m $x > /dev/null 2>&1; echo $?; done; done' | grep -v Segm | sort | uniq -c | xargs)" "12 139"
ok "what was kept stays whole, three programs at once" "$(timeout 300 $S '/tmp/remap k & /tmp/remap k & /tmp/remap k; echo $?; wait; echo done; rm /tmp/remap' | xargs)" "0 done"
ok "the board goes on" "$(timeout 90 $S 'selftest | tail -1; rm /tmp/reach /tmp/o')" "everything works"
rm -r $T; exit $bad
