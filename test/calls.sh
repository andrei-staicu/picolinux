#!/bin/bash
# calls.sh ADDRESS [FIRST] [PROGRAMS] [CALLS]: random calls into the kernel as an ordinary user, on a running board that must not restart
cd "$(dirname "$0")/.."; F=${2:-1}; N=${3:-60}; K=${4:-400}; T=$(mktemp -d); S="sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$1"
python3 kit/picobuild test/c/calls.c -o $T/calls > /dev/null || exit 1; timeout 60 $S 'cat > /tmp/calls; chmod 755 /tmp/calls' < $T/calls; rm -r $T
a=$(timeout 30 $S 'cut -d. -f1 /proc/uptime'); end=$((F + N - 1)); O=$(mktemp)
timeout $((N * 4 + 60)) $S "for i in \$(seq $F $end); do echo \$i; sudo -u nobody timeout 8 /tmp/calls \$i $K > /dev/null 2>&1; done; echo through" > $O 2>&1; last=$(tr -cd '[:print:]\n' < $O | grep -E '^[0-9]+$|^through$' | tail -1); rm $O
sleep 2; for k in 1 2 3 4 5 6; do e=$(timeout 30 $S 'cut -d. -f1 /proc/uptime' 2> /dev/null) && break; sleep 5; done
[ "$last" = through ] && [ "${e:-0}" -ge "$a" ] || { echo "FAIL seed ${last:-none}: uptime $a, then ${e:-no answer}"; exit 1; }
echo "ok   $N programs with $K random calls each, the board goes on"; timeout 30 $S 'killall -9 calls 2> /dev/null; dmesg | grep -i "warn\|bug\|oops" | head; free | grep Mem; ps | wc -l; rm -rf /tmp/calls /tmp/[!.]*'
