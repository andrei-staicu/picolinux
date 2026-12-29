#!/bin/sh
# apollo: this board beside the Apollo Guidance Computer. It had 2048 words of memory and 36864 words of programs, 16 bits each with the parity bit.
f=$(free | awk '/^Mem/ { print $4 }'); n=$((f / 4)); r=; b=; o=
[ -t 1 ] && [ "$(stty size | cut -d' ' -f2)" -ge 86 ] && { img /usr/share/moon.pgm half half; printf '\033[16A'; r='\033[44G'; b='\033[1m'; o='\033[0m'; }
say() { printf "$r%s\n" "$1"; }
head() { printf "$r$b%s$o\n" "$1"; }
say ''
head '                    Apollo 11   this board'
say 'year                1969        2024'
say 'working memory      4 KB        520 KB'
say 'programs            72 KB       4 MB'
say 'clock               1 MHz       2 x 150 MHz'
say 'size                61 x 32 cm  5 x 2 cm'
say ''
say 'Two of them flew on Apollo 11.'
say ''
head "Free here right now: $f KB,"
say "the memory of $n Apollo computers."
say ''
[ -z "$r" ] || printf '\033[2B\033[2K'
