#!/bin/bash
# end-to-end test over the simulated network: sh net-test.sh NET.uf2
rm -f /tmp/kh; pkill -f run_t.cjs; pkill tapd
(NET=$(cat /tmp/netaddr) STAY=1 "$(dirname $0)/run.sh" $1 "$(dirname $0)/net-session.txt" ${2:-250} > /tmp/n1 2>&1 &)
for i in $(seq 60); do sleep 1; [ "$(tr -d '\r' < /tmp/n1 | grep -ac 'VM KB')" -ge 1 ] && break; done
S="timeout 60 sshpass -p luna1234 ssh $(cat /tmp/sshopt) pico@10.7.0.60"
echo "== boot.sh"; $S 'cat /tmp/boot-ok; free'
echo "== binary"; $S 'rx /data/b3 3000' < /tmp/b3; for i in 1 2 3; do $S 'cat /data/b3' | cmp - /tmp/b3 && echo same; done
echo "== exit code"; $S 'sh -c "exit 7"'; echo rc=$?; $S 'cat /nu'; echo rc=$?
echo "== wrong password"; timeout 60 sshpass -p gresit ssh $(cat /tmp/sshopt) -o NumberOfPasswordPrompts=1 pico@10.7.0.60 true; echo rc=$?
echo "== two sessions and a third"
(printf 'echo S1 $$; sleep 12; free; exit\n' | $S -tt > /tmp/i1 2>&1 &); (printf 'echo S2 $$; ps; sleep 12; exit\n' | $S -tt > /tmp/i2 2>&1 &); sleep 9; $S 'echo a treia'; echo rc=$?; sleep 20
for i in 1 2; do echo "-- $i"; tr -d '\r' < /tmp/i$i | sed 's/\x1b\[[0-9;]*[mK]//g' | tail -n +8; done
echo "== dropped connection"; (timeout 8 sshpass -p luna1234 ssh $(cat /tmp/sshopt) pico@10.7.0.60 'sleep 100' ); sleep 3; $S 'ps | grep -v "\["; wifi; date; free'
