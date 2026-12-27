#!/bin/bash
# Who may do what: the web password, pages of other sites, and people who guess passwords. A board has to run: test/dev/dev boot
#   test/login.sh [ADDRESS] [PASSWORD]      as root; the guesser gets an address of its own, 10.7.0.2
IP=${1:-10.7.0.57}; PW=${2:-moonlight}; bad=0; ME=10.7.0.1; EVIL=10.7.0.2; ip addr replace $EVIL/24 dev pico0; ip addr replace 10.7.0.3/24 dev pico0
O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=60 -o NumberOfPasswordPrompts=1 -o PubkeyAuthentication=no"
on() { sshpass -p $PW ssh $O -b $ME root@$IP "$@"; }
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
get() { curl -s -m 60 -o /tmp/login.out -w '%{http_code}' --interface ${FROM:-$ME} "$@"; }
U=http://$IP; EV="Origin: http://evil.example"
ok "open page" "$(get $U/status)" 200
ok "a program that sends no Host" "$(get -H Host: $U/status)" 200
ok "names of this network" "$(for h in pico pico.local PICO.LOCAL:80 pico.lan localhost:8080 "$IP:80" '[fe80::1]'; do get -H "Host: $h" $U/status; echo -n ' '; done)" "200 200 200 200 200 200 200 "
ok "a foreign name for this address" "$(for h in evil.example 10.7.0.57.evil.example pico.local.evil.example evil.local.com:80; do get -H "Host: $h" $U/status; echo -n ' '; done)" "403 403 403 403 "
ok "in small letters, too" "$(get -H "Host:" -H "host: evil.example" $U/status)" 403
ok "a foreign page sends something" "$(get -H "$EV" -d '' "$U/led?1") $(get -H 'Origin: null' -d '' "$U/led?1") $(get -H 'Origin: https://10.7.0.57.evil.example' -d x $U/img)" "403 403 403"
ok "the own page may" "$(get -H "Origin: $U" -d '' "$U/led?1") $(get -H 'Host: pico.local' -H 'Origin: http://pico.local' -d '' "$U/led?0")" "200 200"
ok "a link or a picture changes nothing" "$(get "$U/led?1") $(get "$U/pin?15,1") $(get "$U/tone?1000")" "405 405 405"
ok "web password" "$( printf 'sunflower\nsunflower\n' | on web password | grep -c 'from now on')" 1
ok "without it, with a wrong one, with it" "$(get $U/status) $(get -u x:sunflowe $U/status) $(get -u x:sunflower $U/status) $(get -u :sunflower $U/)" "401 401 200 200"
ok "broken logins" "$(for a in 'Basic' 'Basic ' 'Basic !!!!' 'Bearer c3VuZmxvd2Vy' "Basic $(head -c 3000 /dev/zero | tr '\0' A | head -c 900)"; do FROM=10.7.0.1 get -H "Authorization: $a" $U/status; echo -n ' '; done)" "401 401 401 401 401 "
get -u x:sunflower $U/status > /dev/null
t=$(for i in 1 2 3 4 5 6 7; do FROM=$EVIL get -u x:guess$i $U/status; echo -n ' '; done); ok "guessing at the page" "$t" "401 401 401 401 401 429 429 "
ok "others notice nothing" "$(get -u x:sunflower $U/status)" 200
FROM=$EVIL get -u x:again $U/status > /dev/null; ok "nor may the guesser try SSH now" "$(sshpass -p $PW ssh $O -b $EVIL root@$IP true 2>&1 | grep -c 'too many wrong passwords, wait')" 1
sleep 12; ok "after the wait the right one is good" "$(FROM=$EVIL get -u x:sunflower $U/status)" 200
ok "it survives a restart" "$(on reboot > /dev/null 2>&1; sleep 5; for i in $(seq 60); do sleep 2; r=$(get $U/status); [ "$r" = 401 ] && break; done; echo "$r $(get -u x:sunflower $U/status)")" "401 200"
ok "web password off" "$(on web password off | grep -c 'no password'; get $U/status)" $'1\n200'
# six connections that guess for a minute, and somebody who knows the password
s=$(date +%s%N); on true; echo "      logging in on a quiet board: $((($(date +%s%N) - s) / 1000000)) ms"
rm -f /tmp/login.g*; for k in 1 2 3 4 5 6; do (e=$(($(date +%s) + 60)); while [ $(date +%s) -lt $e ]; do sshpass -p wrong$k ssh $O -b $EVIL root@$IP true >> /tmp/login.g$k 2>&1; sleep .2; done) & done
sleep 25; s=$(date +%s%N); r=$(on echo in); s=$((($(date +%s%N) - s) / 1000000)); ok "logging in while six guess" "$r" in; echo "      it took $s ms"; wait
n=$(cat /tmp/login.g* | grep -c 'Permission denied'); ok "wrong passwords that were looked at in a minute: at most 15" "$([ $n -le 15 ] && echo yes || echo $n)" yes; echo "      $n looked at, $(cat /tmp/login.g* | grep -c 'too many wrong') turned away"
cat > /tmp/login.py <<'X'
import socket, struct, sys, time
def raw(port, data, end=4):
    s = socket.create_connection((sys.argv[1], port), 30); s.settimeout(end); s.sendall(data); d = b''
    try:
        while (x := s.recv(4096)): d += x
    except OSError: pass
    s.close(); return d
if sys.argv[2] == 'length': print(sum(b'bad packet length' in raw(22, b'SSH-2.0-x\r\n' + struct.pack('>I', l) + b'A' * 5000, 20) for l in (0xfffffff4, 0xfffffffc, 0x80000004, 2044)))
else:   # requests that never end, and people who never log in
    w = [socket.create_connection((sys.argv[1], 80), 30) for _ in range(5)]; [s.sendall(b'POST /digit HTTP/1.1\r\nContent-Length: 300\r\n\r\n') for s in w]
    q = [socket.socket() for _ in range(6)]; [s.setblocking(False) or s.connect_ex((sys.argv[1], 22)) for s in q]; time.sleep(3); print('held', flush=True); time.sleep(40)
X
ok "packet lengths that wrap round" "$(python3 /tmp/login.py $IP length)" 4
python3 /tmp/login.py $IP hold > /tmp/login.held & H=$!; until grep -q held /tmp/login.held; do sleep 1; done
ok "logging in beside requests and connections that lead nowhere" "$(sshpass -p $PW ssh $O -b 10.7.0.3 root@$IP echo in)" in; sleep 25; ok "and the page answers again" "$(FROM=10.7.0.3 get $U/status)" 200; kill $H
on 'sleep 30 & echo' < /dev/null > /dev/null; ok "input is whole after a program was left behind" "$(head -c 30000 /dev/zero | on 'cat | wc -c')" 30000
ok "the board is well" "$(on 'free | grep -c Mem')" 1
exit $bad
