#!/bin/sh
# Name, address, time and state of the board on a small display (SSD1306 on GP4 and GP5). To have it always:
#   cp /usr/share/examples/display.sh /etc/init.d/display; service display start
i2c scan | grep -q 0x3c || { echo "no display at 0x3c"; exit 1; }
while :; do
	ip=$(hostname -I)
	oled "$(hostname)\n${ip:-no network}\n\n$(date '+%H:%M  %a %d %b')\nchip $(temp)\nfree $(free | awk '/Mem/ { print $4 }') KB\nup $(uptime | sed 's/.*up *//; s/,.*//')"
	sleep 5
done
