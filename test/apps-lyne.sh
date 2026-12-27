#!/bin/bash
# apps-lyne.sh ADDRESS: the applications in PicoLyne (quiz, panel, lookout) on a running board, with nc, curl and mosquitto at the other end
cd "$(dirname "$0")/.."; A=$1; GW=${2:-10.7.0.1}; bad=0; T=$(mktemp -d); ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="timeout 60 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$A"
left() { $S 'sleep 1; free' | awk '/Mem/ { print $NF }'; }; until_() { for i in $(seq ${3:-60}); do grep -q "$1" "$2" && return; sleep .5; done; }	# waits until this text is in the file
mem() { echo "     available: $(left) KB"; }
start() { local a=$(left); $S "nohup /tmp/$1 > /tmp/${1%% *}.log 2>&1 &"; sleep 2; echo "     ${1%% *}: $((a - $(left))) KB while it runs"; }
$S 'mkdir -p /usr/local/share/quiz /usr/local/share/panel'; for x in quiz panel lookout; do $S "cat > /tmp/$x.lyne; picolyne -o /tmp/$x /tmp/$x.lyne && ls -l /tmp/$x | awk '{ print \"     $x:\", \$5, \"bytes\" }'" < packages/$x/$x.lyne; done
$S 'cat > /usr/local/share/quiz/questions.txt' < packages/quiz/questions.txt; $S 'cat > /usr/local/share/panel/panel.html' < packages/panel/panel.html
# two people play, a third one only makes noise
start quiz; mkfifo $T/ia $T/ib; timeout 90 nc $A 7100 < $T/ia > $T/a & timeout 90 nc $A 7100 < $T/ib > $T/b & exec 5> $T/ia 6> $T/ib
until_ name? $T/a; echo Ann >&5; until_ Romania $T/a; until_ name? $T/b; echo Bob >&6; until_ Romania $T/b; (head -c 20000 /dev/urandom; sleep 1) | timeout 5 nc $A 7100 > /dev/null; echo Paris >&5; until_ '^no' $T/a; echo BUCHAREST >&5; until_ 'Ann knows' $T/b; echo ' bucharest ' >&6; until_ 'eight?' $T/b; echo 56 >&6; until_ 'Bob knows it: .*' $T/a; sleep 1
ok "quiz: wrong, right, and everybody hears of it" "$(grep -c '^no' $T/a) $(grep -c 'Ann knows it' $T/b) $(grep -c 'It was: Bucharest' $T/a)" "1 1 1"; ok "quiz: the next question comes at once" "$(grep -c '2. Seven times eight' $T/a)" 1; ok "quiz: points" "$(grep -A2 'It was: Bucharest' $T/b | grep -cE '^ +[0-9]+  (Ann|Bob)')" 2
exec 6>&-; pkill -f "nc $A 7100" -n; until_ 'Bob leaves' $T/a; ok "quiz: one leaves" "$(grep -c 'Bob leaves with' $T/a)" 1; exec 5>&-; pkill -f "nc $A 7100"; wait; $S 'killall quiz'; mem
# the page, its values and buttons
start "panel secret"; g() { timeout 30 curl -s "http://$A/panel$1"; }; for i in $(seq 20); do g | grep -q '<title>Pico' && break; sleep 1; done
ok "panel: the page" "$(g | md5sum)" "$(md5sum < packages/panel/panel.html)"; g .json > $T/j; ok "panel: the values" "$(python3 -c "import json; d = json.load(open('$T/j')); print(d['visits'] > 1, d['free'] > 50, len(d['warm']) > 1, d['lamps'])")" "True True True {'light': False, 'green': False, 'yellow': False, 'red': False}"
ok "panel: a button needs the password" "$(g '.json?switch=green&key=x')$(g .json | grep -o '"green": [a-z]*')" '{"error": "wrong password"}"green": false'; ok "panel: a button" "$(g '.json?switch=green&key=secret' | grep -o '"green": [a-z]*') $($S 'peek 0xd0000010 | cut -c14')" '"green": true 1'; ok "panel: a lamp that is not there" "$(g '.json?switch=blue&key=secret' | grep -c lamps)" 1; $S 'killall panel'; mem
# two places, one of them goes away; the news go to a broker, to a web hook and to whoever is connected
printf 'listener 1883 %s\nallow_anonymous true\n' $GW > $T/m.conf; mosquitto -c $T/m.conf > /dev/null 2>&1 & M=$!; mkdir $T/www; echo '<h1>Buy it</h1>' > $T/www/shop.html; (cd $T/www; exec python3 -m http.server 8090 --bind $GW > /dev/null 2>&1) & W=$!
python3 -c "
import http.server
class H(http.server.BaseHTTPRequestHandler):
    def do_POST(s): open('$T/hook', 'ab').write(s.rfile.read(int(s.headers['Content-Length'])) + b'\n'); s.send_response(200); s.end_headers(); s.wfile.write(b'ok')
    def log_message(*a): pass
http.server.HTTPServer(('$GW', 8091), H).serve_forever()" & H=$!
nc -lk $GW 8092 > /dev/null & N=$!; sleep 1; timeout 200 mosquitto_sub -h $GW -t house/news > $T/news & Q=$!; touch $T/hook
printf 'tell mqtt %s house/news\ntell web http://%s:8091/hook\nevery 2\ndoor %s 8092   # a comment\nshop http://%s:8090/shop.html Buy\n' $GW $GW $GW $GW | $S 'cat > /tmp/places'
start "lookout /tmp/places"; timeout 150 nc $A 7200 > $T/c & C=$!; until_ '(what' $T/c; ok "lookout: the list" "$(awk '{ print $1, $2 }' $T/c | head -2 | xargs)" "door here shop here"
kill $N; until_ 'door is gone' $T/news 90; until_ 'door is gone' $T/hook 40; ok "lookout: a server is gone" "$(cat $T/news) $(cat $T/hook) $(grep -c 'door is gone' $T/c)" "door is gone door is gone 1"
echo '<h1>Sold</h1>' > $T/www/shop.html; until_ 'shop is gone' $T/hook 90; nc -lk $GW 8092 > /dev/null & N=$!; until_ 'door is back' $T/hook 90; ok "lookout: a word on a page, and back again" "$(xargs < $T/news)" "door is gone shop is gone door is back"; $S 'cat /tmp/lookout.log; killall lookout' > $T/log
kill $M $W $H $N $Q $C 2> /dev/null; $S 'rm -rf /tmp/quiz* /tmp/panel* /tmp/lookout* /tmp/places /usr/local/share/quiz /usr/local/share/panel; free | grep Mem'; [ $bad = 0 ] || cat $T/log; rm -r $T; exit $bad
