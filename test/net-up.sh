#!/bin/sh
# host side of the simulated network
ip tuntap add pico0 mode tap 2>/dev/null; ip addr replace 10.7.0.1/24 dev pico0; ip link set pico0 up
pkill dnsmasq; pkill -f ntp.py; dnsmasq -i pico0 --bind-interfaces --dhcp-range=10.7.0.50,10.7.0.60,1h --address=/#/10.7.0.1 --no-resolv --log-dhcp --log-facility=/tmp/dnsmasq.log --user=root
python3 "$(dirname "$0")/ntp.py" >/dev/null 2>&1 &
