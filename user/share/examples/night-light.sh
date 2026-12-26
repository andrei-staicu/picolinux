#!/bin/sh
# A light sensor on GP26 switches a lamp on GP15. Usage: night-light.sh [LIMIT IN MILLIVOLTS]
limit=${1:-800}
while sleep 1; do
	set -- $(adc 0)			# "READING  MILLIVOLTS mV"
	if [ "$2" -lt "$limit" ]; then gpio 15 1; else gpio 15 0; fi
done
