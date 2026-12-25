#!/bin/sh
# blink the on-board LED until Ctrl-C
while true; do led on; sleep 0.5; led off; sleep 0.5; done
