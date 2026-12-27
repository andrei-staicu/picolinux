#!/bin/bash
# ros.sh ADDRESS: packages/ros on a running board, with the original micro-ROS agent and DDS at the other end.
# Needs MicroXRCEAgent (github.com/eProsima/Micro-XRCE-DDS-Agent) as AGENT=path, and pip install cyclonedds.
cd "$(dirname "$0")/.."; A=$1; bad=0; T=$(mktemp -d); ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="timeout 60 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$A"; peer() { timeout 40 python3 test/ros-peer.py "$@"; }
python3 kit/picobuild packages/ros/ros.c -o $T/ros > /dev/null 2>&1 || { echo "FAIL ros does not compile"; exit 1; }; $S 'cat > /tmp/ros; chmod 755 /tmp/ros; echo 10.7.0.1:8888 > /etc/ros' < $T/ros
ok "without an agent" "$($S '/tmp/ros pub /a Float32 < /dev/null' 2>&1)" "ros: 10.7.0.1: nobody answers at that address; is the agent running with tcp4?"
ready() { for i in $(seq 150); do tail -n +$((L + 1)) $T/agent | grep -q "$1 created" && return; sleep .2; done; }; mark() { L=$(wc -l < $T/agent); }	# the board is as far as this
agent() { ${AGENT:-MicroXRCEAgent} tcp4 --port 8888 -v 6 >> $T/agent 2>&1 & P=$!; sleep 1; }; agent
peer hear /room/temperature Float32 3 25 > $T/a & W=$!; sleep 2; $S 'for i in 21.5 22.25 -3; do sleep 1; echo $i; done | /tmp/ros pub /room/temperature Float32' 2>&1; wait $W; ok "Float32 out" "$(grep -o 'data=[^)]*' $T/a | xargs)" "data=21.5 data=22.25 data=-3.0"
peer hear /words String 2 25 > $T/a & W=$!; sleep 2; $S '(sleep 1; echo "hello there"; echo two; sleep 1) | /tmp/ros pub /words String' 2>&1; wait $W; ok "String out" "$(grep -o 'data=[^)]*' $T/a | xargs)" "data=hello there data=two"
mark; ($S 'timeout 25 /tmp/ros sub /cmd_vel Twist' > $T/b 2>&1) & W=$!; ready datareader; peer say /cmd_vel Twist 5 0.5 -1.25; wait $W; ok "Twist in" "$(sort $T/b | uniq -c | xargs)" "5 0.5 -1.25"
mark; ($S 'timeout 25 /tmp/ros sub /words String' > $T/b 2>&1) & W=$!; ready datareader; peer say /words String 9 "a text of 23 characters"; wait $W; ok "String in" "$(sort $T/b | uniq -c | xargs)" "9 a text of 23 characters"
$S "date -s @$(date +%s) > /dev/null"; peer hear /odom Odometry 1 25 > $T/a & W=$!; sleep 2; $S '(sleep 1; echo "1.5 -2 1.5708 0.25 0.1"; sleep 1) | /tmp/ros pub /odom Odometry' 2>&1; wait $W
ok "Odometry out" "$(python3 - $T/a <<'P'
import re, sys, time
t = open(sys.argv[1]).read(); g = lambda k: [round(float(x), 3) for x in re.findall(k + r'=(-?[\d.e-]+)', t)]
s = int(re.search(r'sec=(\d+)', t)[1]) if 'sec=' in t else 0
print(g('x')[:2], g('y')[:1], g('z')[1:2], g('w'), g('x')[2:3], g('z')[-1:], re.findall(r"frame_id='(\w+)'", t), abs(time.time() - s) < 60)
P
)" "[1.5, 0.0] [-2.0] [0.707] [0.707] [0.25] [0.1] ['odom', 'base_link'] True"
peer hear /imu Imu 1 25 > $T/a & W=$!; sleep 2; $S '(sleep 1; echo ".1 .2 .3 1 2 9.81"; sleep 1) | /tmp/ros pub /imu Imu' 2>&1; wait $W; ok "Imu out" "$(grep -o 'Vector3([^)]*)' $T/a | sed 's/\(\.[0-9]\)[0-9]*/\1/g' | xargs)" "Vector3(x=0.1, y=0.2, z=0.3) Vector3(x=1.0, y=2.0, z=9.8)"
# a robot: both directions in one process
mark; ($S '(for i in $(seq 90); do echo "/odom $i 0 0 0 0"; sleep 0.2; done) | timeout 25 /tmp/ros -n base pub /odom Odometry sub /cmd_vel Twist sub /words String' > $T/b 2>&1) & W=$!; peer hear /odom Odometry 20 25 > $T/a & W2=$!; ready datareader; sleep 2; peer say /cmd_vel Twist 3 1 2 & peer say /words String 1 go; wait $W $W2
ok "both ways at once" "$(sort $T/b | uniq -c | xargs) $(wc -l < $T/a)" "3 /cmd_vel 1 2 1 /words go 20"
mark; ($S 'sleep 30 | /tmp/ros pub /x Float32; echo $?' > $T/b 2>&1) & W=$!; ready datawriter; sleep 1; kill -9 $P; wait $W; ok "the agent goes away" "$(xargs < $T/b)" "ros: the agent has gone 1"
agent; ok "and comes back" "$($S 'echo 1 | /tmp/ros pub /x Float32; echo $?')" 0; ok "nonsense" "$($S '/tmp/ros pub /x Foo < /dev/null; echo hello | /tmp/ros pub /x Float32; echo $?' 2>&1 | xargs)" "ros: /x Foo: this type is not known here ros: no number in: hello 0"
$S 'rm /tmp/ros /etc/ros; free | grep Mem'; kill $P; [ $bad = 0 ] && rm -r $T || echo "see $T"; exit $bad
