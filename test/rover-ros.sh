#!/bin/bash
# rover-ros.sh ADDRESS LOG: rover and ros joined by pipes in both directions, with the original micro-ROS agent and DDS at the other end. After rover.sh and
# ros.sh, on a simulated board started with ROBOT=1500; needs what they need, and the files of robot-parts and rover in /usr/local/share
cd "$(dirname "$0")/.."; A=$1; T=$(mktemp -d); S="timeout 300 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$A"
python3 kit/picobuild packages/ros/ros.c -o $T/ros > /dev/null 2>&1 || exit 1; $S 'cat > /tmp/ros; chmod 755 /tmp/ros' < $T/ros; $S 'cat > /tmp/rover.lyne; picolyne -o /tmp/rover /tmp/rover.lyne; rm /tmp/rover.lyne' < packages/rover/rover.lyne
${AGENT:-MicroXRCEAgent} tcp4 --port 8888 -v 6 > $T/agent 2>&1 & P=$!; sleep 1
($S 'mkfifo /tmp/odom; timeout 14 /tmp/ros -a 10.7.0.1:8888 pub /odom Odometry sub /cmd_vel Twist < /tmp/odom | /tmp/rover --ros > /tmp/odom; echo "ended $?"; free | grep Mem' > $T/b 2>&1) & W=$!
timeout 280 python3 test/ros-peer.py hear /odom Odometry 70 270 > $T/a & H=$!; for i in $(seq 900); do grep -q "datareader created" $T/agent && break; sleep .2; done
timeout 280 python3 test/ros-peer.py say /cmd_vel Twist 2600 0.1 0 > /dev/null & Y=$!; wait $H; kill $Y 2> /dev/null; wait $W; cat $T/b; grep "robot" $2 | tail -2
python3 - $T/a <<'P'; r=$?
import re, sys
x = [float(v) for v in re.findall(r'position=\w+\(x=(-?[\d.e-]+)', open(sys.argv[1]).read())]; good = len(x) >= 50 and x[-1] > .3; print('ok   ' if good else 'FAIL ', f'ros: {len(x)} messages of /odom, x from {x[0] if x else None} to {x[-1] if x else None}'); sys.exit(not good)
P
kill $P; $S 'rm -f /tmp/ros /tmp/odom /tmp/rover'; [ $r = 0 ] && rm -r $T || echo "see $T"; exit $r
