#!/bin/bash
# End-to-end test with a real OpenSSH client and curl. Needs root, sshpass and dnsmasq; with sshd and mosquitto also
# the board's own ssh and mqtt:
#   RADIO=tap test/net-test.sh build/picolinux.uf2         the release image, through the simulated radio chip
#   NETSIM=1 ./build.sh && test/net-test.sh build/picolinux.uf2    without a radio, faster
D=$(cd "$(dirname "$0")" && pwd); W=${PICO_TMP:-/tmp}/pico-net; bad=0
[ ! -e $W ] || mv $W $(mktemp -u $W-old.XXXX); mkdir -p $W; pkill -f run_t.cjs; pkill tapd; sleep 1; "$D/net-up.sh"
sym() { arm-none-eabi-nm "$D/../build/boot/picoboot.elf" | awk -v n=$1 '$3==n{print $1}'; }
head -c 3000 /dev/urandom > $W/bin
[ -n "$RADIO" ] || export NET=$(sym sim_tx),$(sym sim_rx)
STAY=1 "$D/run.sh" "$1" "$D/net-session.txt" ${2:-900} > $W/console 2>&1 &
for i in $(seq 240); do sleep 1; [ "$(tr -d '\r' < $W/console | grep -ac 'TIME COMMAND')" -ge 1 ] && break; done
IP=$(tr -d '\r' < $W/console | sed -n 's/^address: //p' | tail -1); echo "board at ${IP:?no address, see $W/console}"; GW=${IP%.*}.1
O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=$W/known -o LogLevel=ERROR -o ConnectTimeout=60"
S="sshpass -p moonlight ssh $O root@$IP"
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
clean() { tr -d '\r' < $1 | sed 's/\x1b\[[0-9;]*[mK]//g'; }

[ -z "$RADIO" ] || { python3 "$D/net-check.py" name $IP; ok "answers to pico.local" $? 0; }
ok "rc.local and time" "$($S 'cat /tmp/boot-ok' | head -1)" started
$S 'cat /tmp/boot-ok'
$S 'rx /root/bin 3000' < $W/bin; for i in 1 2 3; do $S 'cat /root/bin' > $W/back; cmp $W/bin $W/back; ok "3000 binary bytes, read $i" $? 0; done
$S 'cat > piped' < $W/bin; $S 'cat piped' | cmp - $W/bin; ok "end of input reaches the program" $? 0
echo 'echo a script' | $S sh > $W/script; ok "script on standard input" "$(cat $W/script)" "a script"
SCP="sshpass -p moonlight scp -O $O"; $SCP $W/bin root@$IP: && $SCP root@$IP:bin $W/back; cmp $W/back $W/bin; ok "scp -O there and back" $? 0
SCP="sshpass -p moonlight scp -q $O"; $SCP $W/bin root@$IP:bin2 && $SCP root@$IP:bin2 $W/back2; cmp $W/back2 $W/bin; ok "scp there and back" $? 0
mkdir -p $W/tree/a/b; echo 1 > $W/tree/one; head -c 9000 $W/bin > $W/tree/a/two; echo 3 > $W/tree/a/b/three; chmod 755 $W/tree/one; $SCP -rp $W/tree root@$IP:/tmp && $SCP -rp root@$IP:/tmp/tree $W/tree2; diff -r $W/tree $W/tree2 && [ "$(stat -c %a%Y $W/tree/one)" = "$(stat -c %a%Y $W/tree2/one)" ]; ok "a tree with scp -rp, modes and times" $? 0
printf 'cd /tmp\nput %s x\nrename x y\nls -l y\nchmod 600 y\nmkdir sf\nrename y sf/y\nget sf/y %s\nrm sf/y\nrmdir sf\n-get nothing\nls\n' $W/bin $W/back3 | sshpass -p moonlight sftp $O -oBatchMode=no -b - root@$IP > $W/sftp 2>&1; ok "sftp" "$? $(cmp $W/back3 $W/bin && grep -c ' 3000 .* y$' $W/sftp) $($S 'test -e /tmp/sf || test -e /tmp/y || echo gone; rm -r /tmp/tree')" "0 1 gone"
$S 'sh -c "exit 7"'; ok "exit code" $? 7
$S 'cat /nothing' 2>/dev/null; ok "exit code of a failing command" $? 1
ok "wrong password refused" "$(sshpass -p wrong ssh $O -o NumberOfPasswordPrompts=1 root@$IP true 2>&1 | grep -c 'Permission denied')" 1
for i in 1 2; do ssh-keygen -q -t ed25519 -N '' -C "tester $i" -f $W/id$i; done; $S sshkey add < $W/id1.pub > /dev/null
K="ssh $O -o BatchMode=yes -o IdentitiesOnly=yes"; ok "login with a key" "$($K -i $W/id1 root@$IP echo in)" in
$K -i $W/id2 root@$IP true 2>/dev/null; ok "unknown key refused" $? 255
$S sshkey add --only "'cat /etc/hostname'" < $W/id2.pub > /dev/null; ok "a key tied to a command" "$(for c in 'echo no' '' 'sh -c id'; do echo id | $K -i $W/id2 root@$IP $c 2>/dev/null; done; echo pwd | sftp -i $W/id2 -o BatchMode=yes -o IdentitiesOnly=yes $O root@$IP 2>&1 | grep -c Connected; $S 'sshkey; sshkey del 2' | sed -n '2s, *$,,p')" "$(printf 'pico\npico\npico\n0\n2  only: cat /etc/hostname')"
if [ "$PART" = 3 ]; then python3 "$D/users.py" $IP; ok "six people at once" $? 0; exit $bad; fi	# PART=1, 2 and 3 do one part each; 3 only so
if [ "$PART" != 2 ]; then
$S 'crash' >/dev/null 2>&1; ok "crash over SSH stays in its session" $? 139
# the emulator runs slower than real time, so wait for the clients, not for a fixed time
printf 'echo S1 $$; sleep 12; free; exit\n' | timeout 120 $S -tt > $W/s1 2>&1 & A=$!
printf 'echo S2 $$; ps; sleep 12; exit\n' | timeout 120 $S -tt > $W/s2 2>&1 & B=$!
until grep -aq 'S1 [0-9]' $W/s1 && grep -aq 'S2 [0-9]' $W/s2; do sleep 0.5; done
ok "a third session" "$($S 'echo third')" third; wait $A $B
ok "session 1" "$(clean $W/s1 | grep -c '^S1 [0-9]')" 1; ok "session 2" "$(clean $W/s2 | grep -c '^S2 [0-9]')" 1
clean $W/s1 | grep -a Mem: | tail -1
$S 'sleep 100' & sleep 8; ok "a program running" "$($S ps | grep -c sleep)" 1; pkill -9 -f 'ssh .*sleep 100'; sleep 4
ok "dropped connection cleans up" "$($S 'ps' | grep -c sleep)" 0
U="curl -s -m 60 http://$IP"
$U/ --compressed > $W/page; ok "web page" "$(cmp $W/page "$D/../user/index.html" && echo same)" same
$U/status | tee $W/status; ok "web status" "$(grep -c '"free":[1-9]' $W/status)" 1
$U/moon > $W/moon; cmp $W/moon "$D/../user/share/moon.pgm"; ok "web moon" $? 0
$U/img?blur,edges --data-binary @$W/moon > $W/edges; ok "web filter" "$(head -c 2 $W/edges) $(tail -c 19200 $W/edges | wc -c)" "P5 19200"; head -2 $W/edges | tail -1
$S 'img /usr/share/moon.pgm blur edges' | tail -c 19200 | cmp - <(tail -c 19200 $W/edges); ok "same result over SSH" $? 0
$U'/img?blur;reboot' --data-binary x -o /dev/null -w '%{http_code}' > $W/code; ok "shell characters refused" "$(cat $W/code)" 400
$U/nothing -o /dev/null -w '%{http_code}' > $W/code; ok "unknown page" "$(cat $W/code)" 404
python3 "$D/net-check.py" pictures $IP ${PICTURES:-20}; ok "random pictures" $? 0
ok "scope" "$($U/scope?0,50000 | wc -c)" 2054
$S 'mkdir -p www/d; echo "<p>mine" > www/a.html; cp /usr/share/moon.pgm "www/d/my moon.pgm"; echo secret > www/.x; printf "#!/bin/sh\necho plain \$QUERY_STRING; cat" > www/run; printf "#!/bin/sh\nprintf \"Status: 404 Gone\\\\nX-A: b\\\\n\\\\nbody\\\\n\"" > www/st; chmod +x www/run www/st'
ok "a page of one's own" "$($U/a.html -i | tr -d '\r' | sed -n '1p;2p;$p' | tr '\n' '|')" "HTTP/1.0 200 OK|Content-Type: text/html; charset=utf-8|<p>mine|"
$U/d/my%20moon.pgm | cmp - "$D/../user/share/moon.pgm"; ok "a file with a blank in its name" $? 0
ok "a script as a page" "$($U'/run?q=1%202&b' -d 'sent text')" $'plain q=1%202&b\nsent text'; ok "a script with a header" "$($U/st -i | tr -d '\r' | sed -n '1p;/^X-A/p;$p' | tr '\n' '|')" "HTTP/1.0 404 Gone|X-A: b|body|"
ok "hidden files and .. refused" "$(for p in .x d/../.x ..%2f..%2fetc/passwd %2e%2e/%2e%2e/etc/passwd; do $U/$p --path-as-is -o /dev/null -w '%{http_code} '; done)" "404 404 404 404 "
ok "pins need permission" "$($U/pin?14,1 -d '' -o /dev/null -w '%{http_code} '; $S 'web on 14 > /dev/null'; $U/pin?14,1 -d '' -o /dev/null -w '%{http_code} '; $S 'peek 0xd0000010 | cut -c15; rm -r www; web on > /dev/null')" "403 200 4"
for i in 1 2 3 4 5; do $U/status > $W/p$i & P="$P $!"; done; wait $P; ok "five at once" "$(cat $W/p? | grep -c free)" 5
$S 'sleep 15' & A=$!; $S 'sleep 15' & B=$!; sleep 4; ok "the page while two are logged in" "$($U/status | grep -c free)" 1; wait $A $B
[ -z "$SEVEN" ] || $U/digit --data-binary @$SEVEN
$S 'wifi; date; free; ps'
ok "ping" "$($S "ping -c 2 $GW" | grep -c 'time=')" 2; ok "names" "$($S 'nslookup pool.ntp.org' | grep -c "Address: $GW")" 1
(cd $W && exec python3 -m http.server 8123 --bind $GW > /dev/null 2>&1) & H=$!; sleep 1
$S "cd /tmp; wget -q http://$GW:8123/bin; cat bin; rm bin" | cmp - $W/bin; ok "wget" $? 0; $S "curl -s http://$GW:8123/bin" | cmp - $W/bin; ok "curl" $? 0; kill $H; pkill -f 'http.server 8123'
fi; [ "$PART" != 1 ] || exit $bad
ok "the shell and the text tools" "$(for i in 0 1; do python3 "$D/cases.py" script $i | $S 'cat > /tmp/cases; cd /tmp; sh cases 2>/dev/null; rm cases'; done | diff - "$D/cases.out" | wc -l)" 0
python3 - $W $GW <<'P'	# from yesterday on: the simulated board's clock falls behind
import datetime as d, ipaddress, sys
from cryptography import x509; from cryptography.hazmat.primitives import hashes, serialization as z; from cryptography.hazmat.primitives.asymmetric import ec
w, now = sys.argv[1], d.datetime.now(d.timezone.utc); N = lambda n: x509.Name([x509.NameAttribute(x509.NameOID.COMMON_NAME, n)])
def cert(name, key, issuer, ikey, ext): return x509.CertificateBuilder().subject_name(N(name)).issuer_name(N(issuer)).public_key(key.public_key()).serial_number(x509.random_serial_number()).not_valid_before(now - d.timedelta(1)).not_valid_after(now + d.timedelta(9)).add_extension(*ext).sign(ikey, hashes.SHA256())
a, k = (ec.generate_private_key(ec.SECP256R1()) for _ in 'ak'); pem = z.Encoding.PEM
open(w + '/ca.pem', 'wb').write(cert('Test', a, 'Test', a, (x509.BasicConstraints(True, None), True)).public_bytes(pem)); open(w + '/cert.pem', 'wb').write(cert('x', k, 'Test', a, (x509.SubjectAlternativeName([x509.IPAddress(ipaddress.ip_address(sys.argv[2]))]), False)).public_bytes(pem))
open(w + '/key.pem', 'wb').write(k.private_bytes(pem, z.PrivateFormat.PKCS8, z.NoEncryption()))
P
python3 "$D/../tools/mkroots.py" $W/roots $W/ca.pem > /dev/null; $S 'cat > /tmp/roots' < $W/roots
(cd $W && exec python3 -c "import http.server, ssl; s = http.server.ThreadingHTTPServer(('$GW', 8443), http.server.SimpleHTTPRequestHandler); c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain('cert.pem', 'key.pem'); s.socket = c.wrap_socket(s.socket, server_side=True); s.serve_forever()" > /dev/null 2>&1) & H=$!; sleep 4
$S "SSL_CERT_FILE=/tmp/roots curl -s https://$GW:8443/bin" | cmp - $W/bin; ok "https with a known authority" $? 0; $S "curl -s https://$GW:8443/bin" > /dev/null 2>&1; ok "https with an unknown one refused" $? 60; kill $H; pkill -f 'GW.*8443'; pkill -f "'$GW', 8443"
mkdir -p $W/in/one $W/in/two $W/repo; printf 'version 1.0\ntext First\nbin one.sh\n' > $W/in/one/pkg.txt; echo 'echo one here' > $W/in/one/one.sh; printf 'version 2.1\ntext Second\nneeds one\nbin two.sh\nfile data share/two/data\n' > $W/in/two/pkg.txt; echo 'one; cat /usr/local/share/two/data' > $W/in/two/two.sh; echo two here > $W/in/two/data
KEY=$(python3 "$D/../tools/mkrepo.py" key $W/secret); python3 "$D/../tools/mkrepo.py" build $W/in $W/repo $W/secret > /dev/null
(cd $W && exec python3 -c "import http.server, ssl; s = http.server.ThreadingHTTPServer(('$GW', 8444), http.server.SimpleHTTPRequestHandler); c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain('cert.pem', 'key.pem'); s.socket = c.wrap_socket(s.socket, server_side=True); s.serve_forever()" > /dev/null 2>&1) & H=$!; sleep 3
printf "repo https://$GW:8444/repo\n$KEY\n" | $S 'cat > /etc/pkg.conf'; ok "pkg over https" "$($S 'export SSL_CERT_FILE=/tmp/roots; pkg update; pkg install two > /dev/null; two; pkg list | wc -l; pkg remove two one; ls /usr/local/bin' 2>&1 | tr '\n' '|')" "2 packages|one here|two here|2|two removed|one removed|"
sed -i 's/First/Fir5t/' $W/repo/index; ok "pkg: a changed list" "$($S 'SSL_CERT_FILE=/tmp/roots pkg update' 2>&1)" "pkg: the signature of the list is wrong; nothing was changed"; pkill -f "'$GW', 8444"
ok "a service" "$($S 'printf "#!/bin/sh\nwhile :; do echo tick; sleep 1; done\n" > /etc/init.d/tick; echo "exit 3" > /etc/init.d/bad; service tick enable; service tick start; service bad start > /dev/null; sleep 4; service | tr -s " " | cut -d" " -f1-3; service tick stop; service tick; dmesg | grep -c tick; service bad stop' | tr -s ' 0-9' ' #' | tr '\n' '|')" "bad disabled failed|tick enabled running,|tick enabled stopped|#|"
$S 'echo "* * * * * echo from cron" | crontab -; crontab -l | wc -l; logger -t me a line; dmesg | grep -c "me: a line"' > $W/cron; ok "crontab and logger" "$(tr '\n' ' ' < $W/cron)" "1 1 "; CRON=$(date +%s)
if [ -x /usr/sbin/sshd ]; then
	mkdir -p /run/sshd; ssh-keygen -q -t ed25519 -N '' -f $W/host; $S 'ssh-keygen > /dev/null; ssh-keygen -y' > $W/auth; $S 'cat .ssh/id_ed25519' > $W/idb; chmod 600 $W/idb; ok "ssh-keygen as OpenSSH reads it" "$(ssh-keygen -y -f $W/idb | cut -d' ' -f1,2)" "$(cut -d' ' -f1,2 $W/auth)"
	printf "Port 2222\nListenAddress $GW\nHostKey $W/host\nAuthorizedKeysFile $W/auth\nStrictModes no\nPidFile $W/sshd.pid\nUsePAM no\n" > $W/sshd.conf; /usr/sbin/sshd -f $W/sshd.conf -E $W/sshd.log
	ok "ssh from the board" "$($S "ssh -y -p 2222 $GW 'echo there; exit 7'; echo \$?" 2>/dev/null | tr '\n' ' ')" "there 7 "; ok "ssh: 60 KB through it" "$($S "head -c 60000 /dev/urandom > /tmp/r; md5sum < /tmp/r; ssh -p 2222 $GW cat < /tmp/r | md5sum; rm /tmp/r" | uniq | wc -l)" 1
	$S "scp -P 2222 bin $GW:$W/sb && scp -P 2222 $GW:$W/sb /tmp/sb && cmp bin /tmp/sb && rm /tmp/sb"; ok "scp from the board" "$? $(cmp $W/bin $W/sb)" "0 "; kill $(cat $W/sshd.pid); sleep 1; ssh-keygen -q -t ed25519 -N '' -f $W/host3; sed -i 's/host$/host3/' $W/sshd.conf; /usr/sbin/sshd -f $W/sshd.conf -E $W/sshd.log
	ok "ssh: a changed host key refused" "$($S "ssh -p 2222 $GW echo in" 2>&1 | grep -c 'HAS CHANGED')" 1; kill $(cat $W/sshd.pid)
fi
if which mosquitto > /dev/null; then
	printf "listener 1883 $GW\nallow_anonymous true\n" > $W/mq.conf; mosquitto -c $W/mq.conf > $W/mq.log 2>&1 & M=$!; sleep 1
	ok "mqtt" "$($S "(sleep 3; mqtt pub -h $GW -t a/b -m 'hello there'; seq 2 | mosquitto_pub -h $GW -t a/n -l; mqtt pub -h $GW -t keep -m 21.5 -r)& mqtt sub -h $GW -t 'a/#' -v -C 3; wait; mqtt sub -h $GW -t keep -C 1" | tr '\n' '|')" "a/b hello there|a/n 1|a/n 2|21.5|"; kill $M
fi
ok "mcp" "$(printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"run_picolyne","arguments":{"program":"print 6 * 7"}}}' '{"jsonrpc":"2.0","id":3,"method":"ping"}' | (cat; sleep 8) | $S mcp | python3 -c 'import json, sys; a = [json.loads(l)["result"] for l in sys.stdin]; print(a[0]["protocolVersion"], a[1]["content"][0]["text"].split(), a[2])')" "2025-06-18 ['42', '[exit', 'code', '0]'] {}"
if [ -n "$MCP" ]; then "$MCP" "$D/mcp_test.py" $K -i $W/id1 root@$IP mcp; ok "mcp with the official client" $? 0; fi	# MCP=python with the package mcp
for f in hello basics tricky; do ok "cc: $f.c" "$($S "cat > /tmp/t.c; cd /tmp; cc t.c -o t && ./t" < "$D/c/$f.c" 2>&1 | diff - "$D/c/$f.out" | wc -l)" 0; done
for f in first funcs more shared events calls dicts kinds guide moving; do $S "cat > /tmp/t.lyne; cd /tmp; picolyne t.lyne; rm -f t t.c" < "$D/../picolyne/test/$f.lyne" > $W/lyne 2>&1; ok "our language: $f" "$(cmp -s $W/lyne "$D/../picolyne/test/$f.out" && echo same || head -c 200 $W/lyne)" same; done
$S 'cat > /tmp/tools.lyne' < "$D/../picolyne/test/tools.lyne"; ok "our language: modules" "$($S 'cat > /tmp/t.lyne; cd /tmp; picolyne t.lyne; rm -f t.lyne tools.lyne' < "$D/../picolyne/test/parts.lyne" 2>&1 | diff - "$D/../picolyne/test/parts.out" | wc -l)" 0
ok "tar, gzip, diff" "$($S 'cd /tmp; mkdir ta tb; cp /etc/profile /usr/share/moon.pgm ta; tar czf t.tgz ta; tar xzf t.tgz -C tb; diff tb/ta/profile ta/profile && cmp tb/ta/moon.pgm ta/moon.pgm && tar tzf t.tgz | wc -l; rm -r ta tb t.tgz')" 3
"$D/../kit/picobuild" "$D/fpu.c" -o $W/fpu > /dev/null; ok "floating-point registers of five programs" "$($S 'cat > /tmp/fpu; chmod +x /tmp/fpu; for i in 1 2 3 4 5; do /tmp/fpu $i 40 & done; wait; rm /tmp/fpu' < $W/fpu | grep -c ' 0 wrong')" 5
ok "awk" "$($S "awk '{ n += \$1; if (\$1 % 7 == 0) k[\$1 % 3]++ } END { print n, length(k), k[0] }'" < <(seq 1 5000))" "12502500 3 238"
n=$(( 62 - $(date +%s) + CRON )); [ $n -lt 1 ] || sleep $n; for i in $(seq 12); do $S 'dmesg | grep -q "from cron"' && break; sleep 10; done	# the simulated clock may be behind
ok "crontab ran it" "$($S 'dmesg | grep -c "from cron"; crontab -r' | grep -c '^[1-9]')" 1
ok "restart ends the session" "$(timeout 60 $S reboot 2>&1 | grep -c 'disconnect.*restarting')" 1
for i in $(seq 20); do sleep 2; R=$(timeout 30 $K -i $W/id1 root@$IP 'cat /root/bin' 2>/dev/null | cmp -s - $W/bin && echo same); [ "$R" ] && break; done
ok "back by itself, key and files kept" "$R" same
ok "the enabled service is back" "$($S 'service tick | grep -c running; rm /etc/init.d/*; service tick stop')" 1
python3 "$D/net-check.py" pictures $IP 5; ok "random pictures right after a start" $? 0
[ -z "$RADIO" ] || { python3 "$D/net-check.py" name $IP; ok "still answers to pico.local" $? 0; }
exit $bad
