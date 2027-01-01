#!/bin/sh
# rss: what is new on the pages that you like, as headlines.
#   rss add NAME ADDRESS      a feed (RSS or Atom)      rss          the newest of each      rss NAME       all of one
#   rss NAME 3                what the third one says   rss list, rss remove NAME
F=$HOME/.rss; no() { echo "rss: $*" >&2; exit 1; }
name() { case $1 in ""|*[!A-Za-z0-9_-]*) no "a name has letters and digits" ;; esac; }
get() { u=$(sed -n "s/^$1 //p" "$F" 2> /dev/null | head -1); [ "$u" ] || no "there is no feed '$1' (rss list)"; curl -sSfL -y 20 "$u" | rssio $2 $3; }
case $1 in
add) name "$2"; case $3 in http://?*|https://?*) ;; *) no "rss add NAME http://.." ;; esac; case $3 in *[\'\"\ ]*) no "this is no address" ;; esac; [ -e "$F" ] && sed -i "/^$2 /d" "$F"; echo "$2 $3" >> "$F"; get "$2" 3 ;;
remove) name "$2"; [ -e "$F" ] && sed -i "/^$2 /d" "$F" ;;
list) cat "$F" 2> /dev/null || no "no feed yet: rss add NAME ADDRESS" ;;
"") [ -s "$F" ] || no "no feed yet: rss add NAME ADDRESS"; while read -r n u; do printf '\033[1m%s\033[0m\n' "$n"; get "$n" 5 < /dev/null; done < "$F" ;;
*) name "$1"; case $2 in "") get "$1" 30 ;; *[!0-9]*) no "rss NAME NUMBER" ;; *) get "$1" 0 "$2" ;; esac ;;
esac
