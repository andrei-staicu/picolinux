#!/bin/sh
# Host side of the simulated network: TAP interface, DHCP, DNS and NTP. Needs root and dnsmasq.
D=$(cd "$(dirname "$0")" && pwd)
[ /tmp/tapd -nt "$D/tapd.c" ] || gcc -O2 -o /tmp/tapd "$D/tapd.c"
ip tuntap add pico0 mode tap 2>/dev/null
ip addr replace 10.7.0.1/24 dev pico0; ip link set pico0 up
pkill -f 'dnsmasq -i pico0'; pkill -f "$D/ntp.py"
dnsmasq -i pico0 --bind-interfaces --dhcp-range=10.7.0.50,10.7.0.60,1h --address=/#/10.7.0.1 --no-resolv --log-dhcp --log-facility=/tmp/dnsmasq.log --user=root
nohup python3 "$D/ntp.py" >/dev/null 2>&1 &
