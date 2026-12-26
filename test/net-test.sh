#!/bin/bash
# End-to-end test with a real OpenSSH client and curl. Needs root, sshpass and dnsmasq:
#   RADIO=tap test/net-test.sh build/picolinux.uf2         the release image, through the simulated radio chip
#   NETSIM=1 ./build.sh && test/net-test.sh build/picolinux.uf2    without a radio, faster
D=$(cd "$(dirname "$0")" && pwd); W=/tmp/pico-net; bad=0
mkdir -p $W; rm -f $W/*; pkill -f run_t.cjs; pkill tapd; sleep 1; "$D/net-up.sh"
sym() { arm-none-eabi-nm "$D/../build/boot/picoboot.elf" | awk -v n=$1 '$3==n{print $1}'; }
head -c 3000 /dev/urandom > $W/bin
[ -n "$RADIO" ] || export NET=$(sym sim_tx),$(sym sim_rx)
STAY=1 "$D/run.sh" "$1" "$D/net-session.txt" ${2:-900} > $W/console 2>&1 &
for i in $(seq 240); do sleep 1; [ "$(tr -d '\r' < $W/console | grep -ac 'TIME COMMAND')" -ge 1 ] && break; done
IP=$(tr -d '\r' < $W/console | sed -n 's/^address: //p' | tail -1); echo "board at ${IP:?no address, see $W/console}"; GW=${IP%.*}.1
O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=$W/known -o LogLevel=ERROR -o ConnectTimeout=60"
S="sshpass -p moonlight ssh $O root@$IP"
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
clean() { tr -d '\r' < $1 | sed 's/\x1b\[[0-9;]*[mK]//g'; }

[ -z "$RADIO" ] || { python3 "$D/net-check.py" name $IP; ok "answers to pico.local" $? 0; }
ok "rc.local and time" "$($S 'cat /tmp/boot-ok' | head -1)" started
$S 'cat /tmp/boot-ok'
$S 'rx /root/bin 3000' < $W/bin; for i in 1 2 3; do $S 'cat /root/bin' > $W/back; cmp $W/bin $W/back; ok "3000 binary bytes, read $i" $? 0; done
$S 'cat > piped' < $W/bin; $S 'cat piped' | cmp - $W/bin; ok "end of input reaches the program" $? 0
echo 'echo a script' | $S sh > $W/script; ok "script on standard input" "$(cat $W/script)" "a script"
SCP="sshpass -p moonlight scp -O $O"; $SCP $W/bin root@$IP: && $SCP root@$IP:bin $W/back; cmp $W/back $W/bin; ok "scp there and back" $? 0
$S 'sh -c "exit 7"'; ok "exit code" $? 7
$S 'cat /nothing' 2>/dev/null; ok "exit code of a failing command" $? 1
ok "wrong password refused" "$(sshpass -p wrong ssh $O -o NumberOfPasswordPrompts=1 root@$IP true 2>&1 | grep -c 'Permission denied')" 1
for i in 1 2; do ssh-keygen -q -t ed25519 -N '' -C "tester $i" -f $W/id$i; done; $S sshkey add < $W/id1.pub > /dev/null
K="ssh $O -o BatchMode=yes -o IdentitiesOnly=yes"; ok "login with a key" "$($K -i $W/id1 root@$IP echo in)" in
$K -i $W/id2 root@$IP true 2>/dev/null; ok "unknown key refused" $? 255
$S 'crash' >/dev/null 2>&1; ok "crash over SSH stays in its session" $? 139
# the emulator runs slower than real time, so wait for the clients, not for a fixed time
printf 'echo S1 $$; sleep 12; free; exit\n' | timeout 120 $S -tt > $W/s1 2>&1 & A=$!
printf 'echo S2 $$; ps; sleep 12; exit\n' | timeout 120 $S -tt > $W/s2 2>&1 & B=$!
until grep -aq 'S1 [0-9]' $W/s1 && grep -aq 'S2 [0-9]' $W/s2; do sleep 0.5; done
$S 'echo third' >/dev/null 2>&1; ok "third session refused" $? 255; wait $A $B
ok "session 1" "$(clean $W/s1 | grep -c '^S1 [0-9]')" 1; ok "session 2" "$(clean $W/s2 | grep -c '^S2 [0-9]')" 1
clean $W/s1 | grep -a Mem: | tail -1
$S 'sleep 100' & sleep 8; ok "a program running" "$($S ps | grep -c sleep)" 1; pkill -9 -f 'ssh .*sleep 100'; sleep 4
ok "dropped connection cleans up" "$($S 'ps' | grep -c sleep)" 0
U="curl -s -m 60 http://$IP"
$U/ --compressed > $W/page; ok "web page" "$(cmp $W/page "$D/../user/index.html" && echo same)" same
$U/status | tee $W/status; ok "web status" "$(grep -c '"free":[1-9]' $W/status)" 1
$U/moon > $W/moon; cmp $W/moon "$D/../user/share/moon.pgm"; ok "web moon" $? 0
$U/img?blur,edges --data-binary @$W/moon > $W/edges; ok "web filter" "$(head -c 2 $W/edges) $(tail -c 19200 $W/edges | wc -c)" "P5 19200"; head -2 $W/edges | tail -1
$S 'img /usr/share/moon.pgm blur edges' | tail -c 19200 | cmp - <(tail -c 19200 $W/edges); ok "same result over SSH" $? 0
$U'/img?blur;reboot' --data-binary x -o /dev/null -w '%{http_code}' > $W/code; ok "shell characters refused" "$(cat $W/code)" 400
$U/nothing -o /dev/null -w '%{http_code}' > $W/code; ok "unknown page" "$(cat $W/code)" 404
python3 "$D/net-check.py" pictures $IP ${PICTURES:-20}; ok "random pictures" $? 0
ok "scope" "$($U/scope?0,50000 | wc -c)" 2054
for i in 1 2 3 4 5; do $U/status > $W/p$i & P="$P $!"; done; wait $P; echo "five at once: $(cat $W/p? | grep -c free) answered"
[ -z "$SEVEN" ] || $U/digit --data-binary @$SEVEN
$S 'wifi; date; free; ps'
ok "ping" "$($S "ping -c 2 $GW" | grep -c 'time=')" 2; ok "names" "$($S 'nslookup pool.ntp.org' | grep -c "Address: $GW")" 1
(cd $W && exec python3 -m http.server 8123 --bind $GW > /dev/null 2>&1) & H=$!; sleep 1
$S "cd /tmp; wget -q http://$GW:8123/bin; cat bin; rm bin" | cmp - $W/bin; ok "wget" $? 0; $S "curl -s http://$GW:8123/bin" | cmp - $W/bin; ok "curl" $? 0; kill $H; pkill -f 'http.server 8123'
ok "the shell and the text tools" "$(python3 "$D/cases.py" script | $S 'cat > /tmp/cases; cd /tmp; sh cases 2>/dev/null' | diff - "$D/cases.out" | wc -l)" 0
ok "restart ends the session" "$(timeout 60 $S reboot 2>&1 | grep -c 'disconnect.*restarting')" 1
for i in $(seq 20); do sleep 2; R=$(timeout 30 $K -i $W/id1 root@$IP 'cat /root/bin' 2>/dev/null | cmp -s - $W/bin && echo same); [ "$R" ] && break; done
ok "back by itself, key and files kept" "$R" same
python3 "$D/net-check.py" pictures $IP 5; ok "random pictures right after a start" $? 0
[ -z "$RADIO" ] || { python3 "$D/net-check.py" name $IP; ok "still answers to pico.local" $? 0; }
exit $bad
