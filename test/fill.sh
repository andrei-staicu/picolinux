#!/bin/bash
# Programs that fill the terminal's buffer to the last byte must not sleep for ever. A board has to run: test/dev/dev boot
IP=${1:-10.7.0.57}; O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR"; bad=0
for n in 64 128 192 256 512 1024; do
	r=$(timeout 60 sshpass -p ${2:-moonlight} ssh -tt $O root@$IP "head -c 120000 /dev/zero | tr '\\0' x | dd bs=$n 2>/dev/null; echo; echo done" | tr -d '\r\n' | wc -c)
	[ $r = 120004 ] && echo "ok    pieces of $n" || { echo "FAIL  pieces of $n: $r of 120004"; bad=1; }
done; exit $bad
