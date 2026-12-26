#!/bin/bash
# Cuts the power while packages are installed, replaced and removed on the simulated flash; afterwards one is there completely or not at all.
#   test/pkg-cut.sh build/picolinux.uf2 [ROUNDS]
D=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d /tmp/pkgcutXXXX); bad=0; n=0
for v in 1 2; do mkdir -p $W/p$v/one; { printf "version $v.0\ntext Test\nbin whole.sh\n"; for i in 1 2 3 4 5 6; do echo "file t$i share/one/$((i + v))"; head -c 1500 /dev/zero | tr '\0' $v > $W/p$v/one/t$i; done; } > $W/p$v/one/pkg.txt; echo 'cat /usr/local/share/one/* | tr -d "\n" | wc -c; cat /usr/local/share/one/* | tr -d "\n" | fold -w 1 | sort | uniq -c | wc -l' > $W/p$v/one/whole.sh; done
python3 "$D/../tools/mkrepo.py" key $W/k > /dev/null; for v in 1 2; do python3 "$D/../tools/mkrepo.py" build $W/p$v $W/r $W/k > /dev/null; done
{ for v in 1 2; do echo "base64 -d > /root/$v.tgz <<END"; base64 $W/r/one-$v.0.tgz; echo END; done; echo sync; echo 'ls -l /root'; } > $W/prepare
A='pkg install /root/1.tgz'; B='pkg install /root/2.tgz'; C='pkg remove one'; i=0; for w in "$A; $B; $C" "$B; $C; $A" "$C; $A; $B"; do echo "echo GO; while true; do $w; done > /dev/null 2>&1" > $W/work$i; i=$((i+1)); done
printf 'pkg list > /tmp/x; cat /tmp/x; echo "RESULT $(tail -n 1 /tmp/x | tr -s " " | cut -d" " -f1,2) / $(whole 2>/dev/null | tr "\\n" " ") / $(ls /usr/local/share 2>/dev/null) / $(ls /data/pkg | tr "\\n" " ")"\n' > $W/check
FLASHOUT=$W/f CUT=3000 "$D/run.sh" $1 <(cat $W/prepare; echo 'echo GO; sleep 9') 90 > $W/log 2>&1; grep -ac "tgz" $W/log
for i in $(seq ${2:-15}); do
	FLASHIN=$W/f FLASHOUT=$W/f CUT=$((RANDOM % 900 + 1)) "$D/run.sh" $1 $W/work$((i % 3)) 90 > $W/log 2>&1; cut=$(grep -a "power cut" $W/log)
	FLASHIN=$W/f "$D/run.sh" $1 $W/check 60 2>&1 | tr -d '\r' | sed 's/\x1b\[[0-9;]*[mK]//g' > $W/out; r=$(grep -a "^RESULT" $W/out | tr -cd "[:print:]" | tr -s " " | sed "s, *\$,,"); u=$(grep -a "^Finishing" $W/out)
	case $r in "RESULT one 1.0 / 9000 1 / one / db" | "RESULT one 2.0 / 9000 1 / one / db" | "RESULT / / / db") ;; *) bad=1; r="WRONG $r";; esac; echo "$i:$cut: $r $u"
done
exit $bad
