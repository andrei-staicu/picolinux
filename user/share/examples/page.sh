#!/bin/sh
# A web page made by a script. To try it:
#   mkdir -p /root/www; cp /usr/share/examples/page.sh /root/www/index.cgi; web on
# then open http://pico.local. What follows a "?" is in $QUERY_STRING, what a form sends on standard input.
case $QUERY_STRING in led=*) led ${QUERY_STRING#led=};; esac
cat <<END
Content-Type: text/html

<!doctype html><meta name=viewport content="width=device-width"><title>$(hostname)</title>
<body style="font:18px sans-serif;margin:2em">
<h1>Hello from $(hostname)</h1>
<p>It is $(date +%H:%M) here and the chip has $(temp).
<p><a href="?led=on">LED on</a> <a href="?led=off">LED off</a> <a href="/board">the board</a>
END
