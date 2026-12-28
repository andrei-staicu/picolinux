#!/bin/bash
# The list of logins. A board has to run: test/dev/dev boot     test/guard.sh [ADDRESS] [PASSWORD]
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
on 'adduser eve > /dev/null; su - eve -c "last; lastb"' > $T/eve 2>&1; ok "not for users" "$(grep -c 'only root' $T/eve) $(wc -l < $T/eve)" "2 2"; on 'deluser eve > /dev/null; rm -r /home/eve'
rm -r $T; exit $bad
