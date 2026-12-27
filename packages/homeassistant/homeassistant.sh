# homeassistant: the board's sensors and switches appear in Home Assistant by themselves, through its MQTT broker.
# What there is stands in /etc/homeassistant; `homeassistant example` writes a first one, `homeassistant` runs, as a service:
#   printf '#!/bin/sh\nexec homeassistant\n' > /etc/init.d/homeassistant; chmod +x /etc/init.d/homeassistant; service homeassistant start
F=/etc/homeassistant; H=$(hostname)
if [ "$1" = example ]; then
	[ -e $F ] && { echo "$F is there already"; exit 1; }
	cat > $F << 'EOF'
# the computer with the broker, and its account when it has one:   broker HOST [USER PASSWORD]
broker 10.0.0.5
# how often the sensors are read, in seconds
every 30
# sensor ID KIND UNIT COMMAND     KIND is a "device class" of Home Assistant (temperature, humidity, voltage, distance ..) or -
sensor chip temperature °C temp -n
# switch ID COMMAND               the command gets 1 or 0 as its last word
switch led led
# switch lamp gpio 15
EOF
	chmod 600 $F; echo "now write the address of the broker into $F"; exit 0
fi
[ -r $F ] || { echo "homeassistant: no $F; homeassistant example writes one" >&2; exit 2; }
every=30
while read what a b; do
	case "$what" in broker) MQTT_HOST=$a; set -- $b; account="${1:+-u $1 -P $2}" ;; every) every=$a ;; esac
done < $F
export MQTT_HOST
say() { mqtt pub $account -t "$1" -m "$2" $3; }
about() { echo "\"name\":\"$1\",\"unique_id\":\"pico_${H}_$1\",\"state_topic\":\"pico/$H/$1\",\"device\":{\"identifiers\":[\"pico_$H\"],\"name\":\"$H\",\"model\":\"PicoLinux\"}"; }
tell() {	# what the board has; the broker keeps it for a Home Assistant that starts later
	while read what id kind unit cmd; do
		case "$what" in
		sensor) c=; [ "$kind" != - ] && c=",\"device_class\":\"$kind\""; say "homeassistant/sensor/$H/$id/config" "{$(about $id)$c,\"unit_of_measurement\":\"$unit\",\"expire_after\":$((every * 3 + 30))}" -r || return 1 ;;
		switch) say "homeassistant/switch/$H/$id/config" "{$(about $id),\"command_topic\":\"pico/$H/$id/set\",\"payload_on\":\"1\",\"payload_off\":\"0\"}" -r || return 1 ;;
		esac
	done < $F
}
until tell; do sleep 20; done
(while :; do
	while read what id kind unit cmd; do [ "$what" = sensor ] && v=$($cmd) && say "pico/$H/$id" "$v"; done < $F
	sleep $every
done) &
while :; do
	mqtt sub $account -v -t "pico/$H/+/set" | while read topic value; do
		id=${topic%/set}; id=${id##*/}
		while read what name cmd; do
			[ "$what $name" = "switch $id" ] && case "$value" in 0|1) $cmd $value > /dev/null && say "pico/$H/$id" $value -r ;; esac
		done < $F
	done
	sleep 10
done
