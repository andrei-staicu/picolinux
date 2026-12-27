#!/bin/bash
# homeassistant.sh ADDRESS: the package on a running board, with mosquitto as the broker at 10.7.0.1. What a real Home Assistant makes of it is not tested here.
cd "$(dirname "$0")/.."; A=$1; bad=0; T=$(mktemp -d); ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="timeout 60 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$A"
printf 'listener 1883 10.7.0.1\nallow_anonymous true\n' > $T/m; mosquitto -c $T/m > $T/log 2>&1 & M=$!; sleep 1; mosquitto_sub -h 10.7.0.1 -v -t '#' > $T/all & L=$!
wait_for() { for i in $(seq 100); do grep -q "$1" $T/all && return; sleep .3; done; echo "FAIL nothing came like $1"; bad=1; }
(echo '#!/bin/sh'; cat packages/homeassistant/homeassistant.sh) | $S 'cat > /tmp/ha; chmod 755 /tmp/ha; rm -f /etc/homeassistant; /tmp/ha 2>&1; /tmp/ha example; sed -i "s/10.0.0.5/10.7.0.1/; s/every 30/every 3/" /etc/homeassistant' > $T/o
ok "without a file" "$(head -1 $T/o)" "homeassistant: no /etc/homeassistant; homeassistant example writes one"
$S 'nohup /tmp/ha > /tmp/ha.log 2>&1 & sleep 1'; wait_for '^pico/pico/chip'; wait_for 'homeassistant/switch'
python3 - $T/all <<'P'; ok "what Home Assistant is told is JSON with all it needs" $? 0
import json, sys
c = {t: json.loads(v) for t, _, v in (l.partition(' ') for l in open(sys.argv[1])) if t.endswith('/config')}
s, w = c['homeassistant/sensor/pico/chip/config'], c['homeassistant/switch/pico/led/config']
assert s['unit_of_measurement'] == '°C' and s['device_class'] == 'temperature' and s['state_topic'] == 'pico/pico/chip' and s['unique_id'] != w['unique_id'] and s['device'] == w['device'] and w['command_topic'] == 'pico/pico/led/set', c
P
ok "the temperature is a number" "$(grep -m1 '^pico/pico/chip' $T/all | grep -cE ' [0-9]+(\.[0-9]+)?$')" 1
sleep 2; mosquitto_pub -h 10.7.0.1 -t pico/pico/led/set -m 1; wait_for '^pico/pico/led 1'; echo "ok   the switch"
mosquitto_pub -h 10.7.0.1 -t pico/pico/led/set -m '$(reboot)'; mosquitto_pub -h 10.7.0.1 -t pico/pico/led/set -m 0; wait_for '^pico/pico/led 0'; ok "kept by the broker" "$(timeout 5 mosquitto_sub -h 10.7.0.1 -t 'homeassistant/#' -C 2 | wc -l)" 2
$S 'killall ha sh mqtt 2> /dev/null; ps | grep -c "[h]a$"; rm /etc/homeassistant /tmp/ha*; free | grep Mem'; kill $M $L; rm -r $T; exit $bad
