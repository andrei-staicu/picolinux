# station: writes a measurement down every few minutes and shows the last days as a graph in the browser
# station on [MINUTES] [COMMAND]    COMMAND prints one number, or several with a space between; without one it is the temperature of the chip
#         off | now | show          show draws the last hours in the terminal
D=/root/www/station F=$D/data.csv
case $1 in
on)	n=${2:-5}; c=${3:-temp}; mkdir -p $D; echo "$c" > $D/.command; [ -f $F ] || : > $F
	ln -sf /usr/local/share/station/index.html $D/index.html
	( crontab -l 2> /dev/null | grep -v "station now"; echo "*/$n * * * * station now" ) > /tmp/station.$$; crontab /tmp/station.$$; rm /tmp/station.$$
	station now; web on > /dev/null; echo "http://$(hostname).local/station/";;
off)	crontab -l | grep -v "station now" > /tmp/station.$$; crontab /tmp/station.$$; rm /tmp/station.$$;;
now)	v=$(sh -c "$(cat $D/.command)" | tr -cs '0-9.\n-' ' ' | head -1); [ -n "$v" ] && echo "$(date +%s) $v" >> $F
	[ $(wc -c < $F) -gt 120000 ] && { tail -c 80000 $F | sed 1d > $F.new; mv $F.new $F; };;
show)	tail -n 60 $F | awk '{ v[NR] = $2; if (NR == 1 || $2 < a) a = $2; if (NR == 1 || $2 > b) b = $2 } END { if (b == a) b = a + 1; for (r = 10; r >= 0; r--) { l = sprintf("%7.1f ", a + (b - a) * r / 10); for (i = 1; i <= NR; i++) l = l ((v[i] - a) / (b - a) * 10 >= r - .5 ? "#" : " "); print l } }';;
*)	echo "usage: station on [MINUTES] [COMMAND] | off | now | show" >&2; exit 2;;
esac
