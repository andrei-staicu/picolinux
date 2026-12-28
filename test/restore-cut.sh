#!/bin/bash
# Cuts the power at random moments while `restore` unpacks (GO) and while the next start puts the files in their place.
#   test/restore-cut.sh build/picolinux.uf2 [ROUNDS]
# Afterwards everything must be as before the restore, or everything as in the backup, and nothing may be left over.
D=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d); bad=0; U=$1
cat > $T/prepare <<'X'
mkdir -p /data/mine /root/deep/er; for i in 1 2 3 4 5 6; do yes backup | head -900 > /root/r$i; yes backup | head -500 > /data/mine/m$i; echo backup > /root/deep/er/d$i; done; backup /data/b.tgz
for i in 1 2 3 4 5 6; do yes later | head -900 > /root/r$i; yes later | head -500 > /data/mine/m$i; echo later > /root/deep/er/d$i; done; touch /root/extra; sync; echo ready
X
echo 'echo GO; restore /data/b.tgz' > $T/restore
echo 'cat /root/r? /data/mine/m? /root/deep/er/d? | sort | uniq -c; ls -A /data | grep -c resto; ls /root/extra 2>&1 | grep -c No; cat /etc/hostname; wc -l < /etc/passwd' > $T/check
FLASHOUT=$T/base "$D/run.sh" $U $T/prepare 120 > $T/log 2>&1; grep -aq '^ready' $T/log || { tail -20 $T/log; echo "the first part went wrong"; exit 1; }
for i in $(seq ${2:-12}); do
	if [ $((i % 2)) = 1 ]; then W=GO; CUT=$((RANDOM % 450 + 1)); else W='Putting the backup'; CUT=$((RANDOM % 120 + 1)); fi
	WORD=$W CUT=$CUT FLASHIN=$T/base FLASHOUT=$T/after "$D/run.sh" $U $T/restore 120 > $T/log 2>&1; cut=$(grep -a "power cut" $T/log | tail -1)
	FLASHIN=$T/after "$D/run.sh" $U $T/check 60 2>&1 | tr -d '\r' | sed 's/\x1b\[[0-9;]*[mK]//g' > $T/out
	got=$(grep -aE '^ +[0-9]+ (backup|later)$|^[0-9]+$|^pico$' $T/out | xargs)
	case $got in "8406 backup 0 1 pico 3") r="ok   as in the backup";; "8406 later 0 0 pico 3") r="ok   as before";; *) r="FAIL $got"; bad=1; cp $T/out /tmp/restore-cut.$i;; esac
	echo "$r   ($W, $CUT ms; ${cut:-no cut})"
done
rm -r $T; exit $bad
