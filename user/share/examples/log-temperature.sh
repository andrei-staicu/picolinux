#!/bin/sh
# Adds a line with the time and the chip temperature to a file, once a minute.
# To run it at every start, add this to /etc/rc.local:  /usr/share/examples/log-temperature.sh &
file=${1:-/root/temperature.csv}
[ -f "$file" ] || echo "time,celsius" > "$file"
while true; do
	t=$(temp)
	echo "$(date '+%F %T'),${t% C}" >> "$file"
	sleep 60
done
