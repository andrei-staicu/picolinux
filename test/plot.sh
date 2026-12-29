#!/bin/bash
# plot.sh RUN..: plot and pinout, with a command that takes one line for the shell: `DIR/run.sh -c` (test/pc.sh; plot only) or `ssh root@pico.local`
bad=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
r() { timeout 60 "${R[@]}" "$1" 2>&1 | tr -d '\r'; }; R=("$@")
ok "a slope from the lower left to the upper right" "$(r 'seq 0 135 | plot -h 2' | sed 's/^ *//; s/ *$//')" "150 ┤                                           ⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⠤⠤⠤⠤⠤⠤⠤⠤⠤⠤⠔⠒⠒⠒
0 ┤⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⣀⠤⠤⠤⠤⠤⠤⠤⠤⠤⠤⠔⠒⠒⠒⠒⠒⠒⠒⠒⠒⠒⠊⠉⠉⠉⠉⠉⠉⠉⠉⠉⠉
135   from 0 to 135, mean 67.5, 136 numbers"
ok "numbers among words, three in a line" "$(r 'printf "t=1.5 C, h=40 %%\nt=-2.25 C, h=50 %%\n" | plot -h 3' | tail -2 | sed 's/^ *//')" "-2.25   from -2.25 to 1.5, mean -0.375, 2 numbers
50   from 40 to 50, mean 45, 2 numbers"
ok "a name with a digit is no number" "$(r 'printf "GP26 7\nGP26 9\n" | plot -h 2' | tail -1 | sed 's/^ *//')" "9   from 7 to 9, mean 8, 2 numbers"
ok "large ones" "$(r 'seq 5000000 1000000 7000000 | plot -h 4' | tail -1 | sed 's/^ *//')" "7000000   from 5000000 to 7000000, mean 6000000, 3 numbers"
ok "small, then large" "$(r 'printf "1\n3000000\n" | plot -h 4' | tail -1 | sed 's/^ *//')" "3000000   from 1 to 3000000, mean 1500000, 2 numbers"
ok "always the same" "$(r 'printf "5\n5\n5\n" | plot -h 3' | grep -c '┤')" 3
ok "only the last 300 are kept" "$(r 'seq 1000 | plot -h 2 | tail -1' | sed 's/^ *//')" "1000   from 865 to 1000, mean 932.5, 136 numbers"
ok "no last line end, a title, a file" "$(r 'printf "1\n2" > /tmp/plot.t; plot -h 2 -t Two /tmp/plot.t | sed -n "1p;\$p"; rm /tmp/plot.t' | sed 's/^ *//')" "Two
2   from 1 to 2, mean 1.5, 2 numbers"
ok "nothing to draw" "$(r 'echo hello | plot; echo $?')" "plot: there were no numbers
1"
case "$1" in *run.sh) ;; *)
	r 'gpio 15 1; gpio 14 up; pwm 2 1000 50' > /dev/null
	ok "pinout: a pin that is driven" "$(r 'pinout 15' | head -1)" "GP15, number 20 on the board, now: out 1"
	ok "one with pulses" "$(r 'pinout gp2' | sed -n '1p;5p' | cut -c1-49)" "GP2, number 4 on the board, now: PWM1 A
  PWM1 A    brightness, tones, servos: pwm"
	ok "one that measures" "$(r 'pinout 26' | tail -1)" "  ADC0      voltage, 0 to 3.3 V: adc, scope"
	ok "the whole board" "$(r pinout | wc -l) $(r pinout | grep -o 'GP[0-9]*' | sort -u | wc -l) $(r pinout | grep -c GND)" "21 26 4"
	ok "every pin has its number" "$(r pinout | sed 's/[^0-9A-Z_ ]/ /g' | grep -o ' [0-9][0-9]* .* [0-9][0-9]* ' | awk 'NR > 1 { }; END { print NR }')" 20
	ok "a pin of the radio" "$(r 'pinout 24; echo $?')" "pinout: the pin must be 0-22 or 26-28
1"; r 'gpio 15 in; gpio 14 in; pwm 2 off' > /dev/null ;; esac
exit $bad
