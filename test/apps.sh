#!/bin/bash
# apps.sh ADDRESS: the applications of packages/ on a running board, with the usual tools at the other end (redis-tools, mosquitto-clients, nc)
cd "$(dirname "$0")/.."; A=$1; bad=0; T=$(mktemp -d); ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="timeout 60 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$A"
for x in chat kv mqttd; do python3 kit/picobuild packages/$x/$x.c -o $T/$x > /dev/null 2>&1 || { echo "FAIL $x does not compile"; exit 1; }; $S "cat > /tmp/$x; chmod 755 /tmp/$x" < $T/$x; done
start() { $S "cd /tmp; sudo -u nobody nohup /tmp/$1 > /tmp/${1%% *}.log 2>&1 &"; sleep 2; }; r() { timeout 20 redis-cli -h $A "$@" 2>&1 | tr '\n' ' ' | sed 's/ $//'; }
start "kv -m 40"
ok "kv: ping" "$(r ping)" PONG; ok "kv: set and get" "$(r set lamp "on and on") $(r get lamp)" "OK on and on"; ok "kv: nothing there" "$(r get nobody)" ""
ok "kv: counting" "$(r incr n) $(r incrby n 41) $(r decr n)" "1 42 41"; ok "kv: several" "$(r mset a 1 b 2 c 3) $(r mget a b x c)" "OK 1 2  3"; ok "kv: names" "$(r keys '[ab]' | tr ' ' '\n' | sort | xargs)" "a b"
ok "kv: time to live" "$(r set t 1 EX 2) $(r ttl t) $(sleep 3; r exists t)" "OK 2 0"; head -c 3000 /dev/urandom | base64 -w0 > $T/big; ok "kv: 4 KB" "$(r -x set big < $T/big) $(timeout 20 redis-cli -h $A get big | tr -d '\n' | cmp - $T/big && echo same)" "OK same"
ok "kv: it does not take all the memory" "$(for i in 1 2 3 4 5 6 7 8 9 10 11 12; do r -x set big$i < $T/big; echo; done | sort | uniq -c | xargs)" "9 OK 3 OOM the store is full"; ok "kv: an unknown command" "$(r nonsense 1 | xargs)" "ERR unknown command"
ok "kv: 500 requests in one go" "$(for i in $(seq 500); do echo "INCR many"; done | timeout 60 redis-cli -h $A 2>&1 | tail -1)" 500
(printf '*3\r\n$3\r\nSET\r\n$1\r\nz\r\n$99999\r\nx'; sleep 1) | timeout 5 nc $A 6379 > $T/n; ok "kv: nonsense is thrown out" "$(tr -d '\r' < $T/n)" "-ERR Protocol error"
$S 'killall kv; nohup /tmp/kv /root/kv.db > /dev/null 2>&1 & sleep 1; echo' > /dev/null; r set kept yes > /dev/null; sleep 5; $S 'killall kv; sleep 1; nohup /tmp/kv /root/kv.db > /dev/null 2>&1 & sleep 1; echo' > /dev/null; ok "kv: a file keeps it" "$(r get kept)" yes; $S 'killall kv; rm /root/kv.db'
start mqttd; m="timeout 20 mosquitto"
(${m}_sub -h $A -t 'house/+/temp' -C 3 -v > $T/sub; echo done >> $T/sub) & sleep 2; ${m}_pub -h $A -t house/cellar/temp -m 12.5; ${m}_pub -h $A -t house/cellar/light -m 1; ${m}_pub -h $A -q 1 -t house/attic/temp -m 25; $S 'mqtt pub -h 10.7.0.57 -t x -m y > /dev/null 2>&1'; ${m}_pub -h $A -t house/hall/temp -m 20; wait
ok "mqttd: + in a topic, quality 1" "$(xargs < $T/sub)" "house/cellar/temp 12.5 house/attic/temp 25 house/hall/temp 20 done"
${m}_pub -h $A -r -t state/lamp -m on; ok "mqttd: a retained message" "$(${m}_sub -h $A -t 'state/#' -C 1)" on
(timeout 20 mosquitto_sub -h $A -t will/x -C 1 > $T/will) & sleep 1; (timeout -s KILL 3 mosquitto_sub -h $A -t none --will-topic will/x --will-payload gone > /dev/null 2>&1); wait; ok "mqttd: a last will" "$(cat $T/will)" gone
head -c 1500 /dev/urandom | base64 -w0 | head -c 2000 > $T/p; (${m}_sub -h $A -t big -C 1 -N > $T/p2) & sleep 1; ${m}_pub -h $A -t big -f $T/p; wait; ok "mqttd: 2000 bytes" "$(cmp $T/p $T/p2 && echo same)" same
$S 'killall mqttd'; start "mqttd -u me -P secret"; ok "mqttd: a password" "$(${m}_pub -h $A -t a -m b > /dev/null 2>&1; echo $?) $(${m}_pub -h $A -u me -P secret -t a -m b; echo $?)" "4 0"; $S 'killall mqttd'
start chat; (echo Ana; sleep 4; echo "hello Bob"; sleep 2) | timeout 15 nc $A 7000 > $T/ana & sleep 1.5; (echo Bob; sleep 1; echo /who; sleep 4) | timeout 15 nc $A 7000 > $T/bob; wait
ok "chat: who comes, who is here" "$(grep -c 'Bob comes in' $T/ana) $(grep -c '^  Ana' $T/bob)" "1 1"; ok "chat: what is said" "$(grep -o 'Ana: hello Bob' $T/bob)" "Ana: hello Bob"
$S 'killall chat; rm /tmp/chat /tmp/kv /tmp/mqttd; rm -f /tmp/*.log; free | grep Mem'; rm -r $T; exit $bad
