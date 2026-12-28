#!/bin/bash
# udp.sh ADDRESS: datagrams: nc -u against an echo server, wol, logger -n. Run where the simulated network is (test/net-up.sh).
IP=${1:-10.7.0.57}; H=10.7.0.1; bad=0
O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=20"
on() { timeout 60 sshpass -p moonlight ssh $O root@$IP "$@"; }
check() { if [ "$2" = "$3" ]; then echo "ok $1"; else echo "FAIL $1: '$2', expected '$3'"; bad=1; fi; }
T=$(mktemp -d); python3 - "$T" <<'P' &
import socket, sys, select
t = sys.argv[1]; s = {}
for p in (7777, 9, 514):
    x = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); x.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); x.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1); x.bind(('', p)); s[x] = p
open(t + '/up', 'w')
while True:
    for x in select.select(list(s), [], [])[0]:
        d, a = x.recvfrom(3000)
        if s[x] == 7777: x.sendto(d.upper(), a)
        else: open(f'{t}/{s[x]}', 'ab').write(d + (b'\n' if s[x] == 514 else b''))
P
E=$!; trap 'kill $E; rm -rf $T' EXIT; while [ ! -e $T/up ]; do sleep .2; done
check "nc -u: question and answer" "$(echo hello | on "nc -u $H 7777")" HELLO
check "nc -u: 200 bytes" "$(head -c 200 /dev/zero | tr '\0' a | on "nc -u $H 7777" | tr -d '\n' | wc -c)" 200
on "wol 01:23:45:67:89:ab"; sleep 1
check "wol: the packet" "$(python3 -c "d=open('$T/9','rb').read(); print(d == b'\xff'*6 + bytes.fromhex('0123456789ab')*16)")" True
on "echo '02-00-00-00-00-01 nas' > /etc/ethers; wol nas; rm /etc/ethers"; sleep 1
check "wol: a name from /etc/ethers" "$(python3 -c "d=open('$T/9','rb').read(); print(len(d), d[102+6:102+12].hex())")" "204 020000000001"
check "wol: nonsense" "$(on 'wol x 2> /dev/null; echo $?')" 1
on "logger -n $H -t kitchen it is warm; printf 'one\ntwo\n' | logger -n $H"; sleep 1
check "logger -n" "$(tr '\n' '|' < $T/514)" "<14>kitchen: it is warm|<14>root: one|<14>root: two|"
check "the memory comes back" "$(on 'for i in 1 2 3 4 5 6 7 8; do wol 01:23:45:67:89:ab; done; free | awk "/Mem/{print (\$4 > 250)}"')" 1
exit $bad
