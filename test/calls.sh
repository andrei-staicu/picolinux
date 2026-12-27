#!/bin/bash
# calls.sh ADDRESS [FIRST] [PROGRAMS] [CALLS]: random calls into the kernel as an ordinary user, on a running board that must not restart
cd "$(dirname "$0")/.."; F=${2:-1}; N=${3:-60}; K=${4:-400}; T=$(mktemp -d); S="sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$1"
python3 kit/picobuild test/c/calls.c -o $T/calls > /dev/null || exit 1; timeout 60 $S 'cat > /tmp/calls; chmod 755 /tmp/calls' < $T/calls; rm -r $T
b() { timeout 30 $S 'cut -d. -f1 /proc/uptime'; }; a=$(b); done_=0
for i in $(seq $F $((F + N - 1))); do timeout 30 $S "sudo -u nobody timeout 10 /tmp/calls $i $K" > /tmp/calls.out 2>&1; [ $? = 255 ] && { echo "FAIL seed $i: no answer"; sleep 15; exit 1; }; e=$(b); [ -n "$e" ] && [ "$e" -ge "$a" ] || { echo "FAIL seed $i: the board restarted"; exit 1; }; a=$e; done_=$((done_ + 1)); done
echo "ok   $done_ programs with $K random calls each, the board goes on"; timeout 30 $S 'dmesg | grep -i "warn\|bug\|oops" | head; free | grep Mem; rm -f /tmp/calls /tmp/f'
