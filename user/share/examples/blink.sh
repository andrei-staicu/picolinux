#!/bin/sh
# Blinks the LED on the board until Ctrl-C.
while true; do led on; sleep 0.5; led off; sleep 0.5; done
