#!/bin/bash
# own-net.sh UF2: the board as an access point, with a guest who asks for an address, a name, the page and a login. Runs as root in a
# network world of its own (unshare -n). The radio is simulated, so who may join and how far it reaches is not tested.
cd "$(dirname "$0")/.."; bad=0; T=${TMPDIR:-/tmp}; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
test/net-up.sh; I=$(ip -br addr | awk '/10.7.0.1/ { print $1 }'); printf 'passwd\\x0d\\xfemoonlight\\x0d\\xfemoonlight\\x0d\nwifi join "Test Network" secret123\nweb on\nwifi own "Rover 1" drive-me-home\nwifi\nifconfig\n' > $T/own
RADIO=tap STAY=1 setsid test/run.sh "$1" $T/own 600 > $T/own.log 2>&1 & for i in $(seq 90); do sleep 1; grep -aq "192.168.4.1  *netmask\|inet 192.168.4.1\|sessions: 0 of 6" $T/own.log && break; done; sleep 3
ok "the radio is told" "$(grep -ao 'own network "Rover 1" up, password "drive-me-home"' $T/own.log | head -1)" 'own network "Rover 1" up, password "drive-me-home"'
ip addr flush dev $I; ip link set $I up; ip route add 255.255.255.255 dev $I 2> /dev/null; A=$(python3 test/guest.py $I); ok "an address" "$A" "192.168.4.10 mask 255.255.255.0 router 192.168.4.1 names 192.168.4.1"
ok "the same guest, the same address; a second one" "$(python3 test/guest.py $I | cut -d' ' -f1) $(python3 test/guest.py $I 02:00:00:00:00:77 | cut -d' ' -f1)" "192.168.4.10 192.168.4.11"
ok "an address of another network" "$(python3 test/guest.py $I 02:00:00:00:00:77 10.0.0.9)" "refused"
ip addr add 192.168.4.10/24 dev $I; ok "any name is the board" "$(python3 test/guest.py name connectivitycheck.example.com) $(python3 test/guest.py name x.org 28)" "192.168.4.1 none"
ok "the page" "$(curl -s -m 20 http://192.168.4.1/ --compressed | grep -ci '<title>')" 1
ok "a phone that looks for the internet is sent to the page" "$(curl -s -m 20 -o /dev/null -w '%{http_code} %{redirect_url}' -H 'Host: connectivitycheck.example.com' http://192.168.4.1/generate_204)" "302 http://192.168.4.1/"
ok "a login" "$(timeout 40 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@192.168.4.1 'echo in; cut -c2- /etc/wifi | head -1')" $'in\nRover 1'
timeout 40 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@192.168.4.1 'nohup sh -c "sleep 1; wifi join \"Test Network\" secret123" > /tmp/w 2>&1 &' ; ip addr flush dev $I; ip addr add 10.7.0.1/24 dev $I; ip link set $I up; sleep 12
ok "back in a network of others" "$(timeout 40 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@10.7.0.57 'grep -c "10.7.0.57" /tmp/w; free | grep Mem' | tr -s ' ' | cut -d' ' -f1 | xargs)" "1 Mem:"
ok "without a restart" "$(timeout 40 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@10.7.0.57 'dmesg | grep -c "last restart"')" 0
pkill -f '[r]un_t.cjs'; exit $bad
