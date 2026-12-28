#!/bin/bash
# The list of logins and the firewall. A board has to run: test/dev/dev boot     test/guard.sh [ADDRESS] [PASSWORD]
# as root; the others get addresses of their own, 10.7.0.2 and 10.7.0.3
cd "$(dirname "$0")/.."; IP=${1:-10.7.0.57}; PW=${2:-moonlight}; bad=0; T=$(mktemp -d); for i in 2 3; do ip addr replace 10.7.0.$i/24 dev pico0; done
O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=8 -o NumberOfPasswordPrompts=1"
on() { timeout 60 sshpass -p $PW ssh $O -b 10.7.0.${FROM:-1} root@$IP "$@"; }
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
page() { curl -s -m 8 -o /dev/null -w '%{http_code}' --interface 10.7.0.${FROM:-1} http://$IP/status; }
# ---- last, lastb
ssh-keygen -q -t ed25519 -N '' -f $T/k; on sshkey add < $T/k.pub > /dev/null; K=$(on sshkey | wc -l)
FROM=3 on true; sshpass -p wrong ssh $O -b 10.7.0.2 root@$IP true 2> /dev/null; sshpass -p wrong ssh $O -b 10.7.0.2 root@$IP true 2> /dev/null
ssh $O -o BatchMode=yes -o IdentitiesOnly=yes -i $T/k -b 10.7.0.2 root@$IP true; on last > $T/last; on lastb > $T/lastb; cat $T/last $T/lastb
ok "the newest first: who asks" "$(sed -n 1p $T/last | awk '{ print $1, $2, $3 }') $(sed -n 1p $T/last | grep -c 'still here')" "ssh 10.7.0.1 password 1"
ok "a login with a key" "$(sed -n 2p $T/last | awk '{ print $1, $2, $3, $4 }')" "ssh 10.7.0.2 key $K"; ok "one with the password, that is over" "$(sed -n 3p $T/last | grep -c '10.7.0.3 .*password .* - ..:..  (00:0')" 1
ok "at the right time" "$(d=$(date -d "$(sed -n 1p $T/last | awk '{ print $5, $6, $7 }')" +%s); n=$(date -d "$(on 'date "+%b %e %H:%M"')" +%s); [ $((n - d)) -ge 0 ] && [ $((n - d)) -le 60 ] && echo yes || echo $((n - d)))" yes
ok "wrong ones, counted" "$(awk '$2 == "10.7.0.2" { print $1, $(NF-1) }' $T/lastb)" "ssh 2"
printf 'sunflower\nsunflower\n' | on 'web password; web on' > /dev/null; curl -s -o /dev/null -u x:sunflowe --interface 10.7.0.3 http://$IP/status; for i in 1 2 3; do curl -s -o /dev/null -u x$i:sunflower --interface 10.7.0.3 http://$IP/status; done
ok "the page: one line for an address" "$(on last | grep -c '^web  10.7.0.3 ') $(on lastb | grep -c '^web  10.7.0.3 .* 1 wrong')" "1 1"; on web password off > /dev/null
for i in 1 2 3 4 5 6 7 8; do on true; done; ok "only ten are kept" "$(on last | grep -c '^ssh\|^web')" 10
on 'adduser eve > /dev/null; su - eve -c "last; lastb; firewall; firewall off"' > $T/eve 2>&1; ok "not for users" "$(grep -c 'only root' $T/eve) $(wc -l < $T/eve)" "4 4"; on 'deluser eve > /dev/null; rm -r /home/eve'
# ---- the firewall
ok "without rules" "$(on firewall)" "no rules: everybody may come in"
on 'firewall allow 10.7.0.1; firewall deny 10.7.0.2 web; firewall deny 10.7.0.2/31 ssh'
ok "rules" "$(on firewall | head -3)" $'1  allow 10.7.0.1\n2  deny 10.7.0.2 web\n3  deny 10.7.0.2/31 ssh'
ok "SSH" "$(on echo in) $(for f in 2 3; do FROM=$f on true 2> /dev/null; echo $?; done | xargs)" "in 255 255"; ok "the page" "$(for f in 1 2 3; do FROM=$f page; echo; done | xargs)" "200 000 200"
ok "attempts are counted" "$(on firewall | grep -c 'come in; [1-9]')" 1
on 'nohup serve 7000 echo served > /dev/null 2>&1 &' < /dev/null; sleep 2; hi() { timeout 8 python3 -c "import socket; s = socket.create_connection(('$IP', 7000), 5, ('10.7.0.$1', 0)); print(s.recv(99).decode().strip())" 2> /dev/null || echo no; }
ok "a server of one's own" "$(hi 2) $(on 'firewall deny 10.7.0.2 7000'; hi 2) $(hi 3)" "served no served"
ok "calls from the board go on" "$(on 'firewall deny all; ping -c 1 10.7.0.1 | grep -c time=; nc 10.7.0.2 9 2>&1 | grep -c refused' | xargs)" "1 1"
on reboot > /dev/null 2>&1; for i in $(seq 40); do sleep 2; r=$(on echo back 2> /dev/null) && break; done; ok "after a restart they still hold" "$r $(for f in 2 3; do FROM=$f on true 2> /dev/null; echo $?; done | xargs) $(on last | grep -c '^ssh')" "back 255 255 2"
ok "a rule less" "$(on 'firewall del 5; firewall del 9; firewall del 3' 2>&1; FROM=3 on echo in)" $'firewall: there is no such rule\nin'
ok "nonsense is not taken" "$(on 'for r in "allow 10.7.0" "deny 300.1.1.1" "deny 1.2.3.4/33" "deny all 70000" "deny all tcp" "permit all"; do firewall $r; done 2> /dev/null; firewall | grep -c "^[0-9]"')" 3
on 'cp /etc/firewall /tmp/f; echo "deny 10.7.0.x" >> /etc/firewall; firewall load; sleep 40; cp /tmp/f /etc/firewall; firewall load' > $T/w 2>&1 & W=$!; for i in $(seq 40); do grep -q 'nobody comes in' $T/w && break; sleep 1; done
ok "a file that is wrong: nobody but those who are in" "$(on true 2> /dev/null; echo $?) $(grep -c 'line 4' $T/w)" "255 1"; wait $W
on 'firewall off; sshkey del '$K' > /dev/null; web on > /dev/null'; ok "off" "$(FROM=2 on firewall)" "no rules: everybody may come in"
rm -r $T; exit $bad
