#!/bin/bash
# Cuts the power at random moments while /data is being written and checks it after every restart.
#   test/power-cut.sh build/picolinux.uf2 [ROUNDS]
# Files are written under a temporary name and renamed, so each must be complete: old or new, never half.
D=$(cd "$(dirname "$0")" && pwd); F=${PICO_TMP:-/tmp}/cut.flash; rm -f $F; bad=0
cat > /tmp/cut.check <<'X'
for f in /data/f*; do wc $f; done
ls /data | wc
dmesg | grep -i jffs2
X
cat > /tmp/cut.write <<'X'
echo GO; while true; do for i in 1 2 3 4 5 6 7 8 9; do seq 1 500 > /data/t; mv /data/t /data/f$i; done; done
X
for i in $(seq ${2:-30}); do
	[ -f $F ] && export FLASHIN=$F
	CUT=$((RANDOM % 1500 + 1)) FLASHOUT=$F "$D/run.sh" $1 /tmp/cut.write 60 > /tmp/cut.log 2>&1
	cut=$(grep -a "power cut" /tmp/cut.log)
	FLASHIN=$F "$D/run.sh" $1 /tmp/cut.check 60 2>&1 | tr -d '\r' | sed 's/\x1b\[[0-9;]*[mK]//g' > /tmp/cut.out
	n=$(grep -ac "^ *500 *500 *1892" /tmp/cut.out); all=$(grep -acE "^ *[0-9]+ +[0-9]+ +[0-9]+( |$)" /tmp/cut.out)
	echo "$i: $cut: $n files whole, $((all - 1 - n)) damaged; $(grep -a -i "jffs2" /tmp/cut.out | grep -v "version\|dmesg" | sort | uniq -c | head -3 | tr '\n' ';')"
	[ $((all - 1 - n)) = 0 ] && grep -aq "script finished" /tmp/cut.out || { bad=1; cp /tmp/cut.out /tmp/cut.bad.$i; cp $F /tmp/cut.flash.$i; }
done
exit $bad
