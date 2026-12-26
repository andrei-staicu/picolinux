#!/bin/bash
# End-to-end test with a real OpenSSH client and curl. Needs root, sshpass and dnsmasq:
#   RADIO=tap test/net-test.sh build/picolinux.uf2         the release image, through the simulated radio chip
#   NETSIM=1 ./build.sh && test/net-test.sh build/picolinux.uf2    without a radio, faster
D=$(cd "$(dirname "$0")" && pwd); W=/tmp/pico-net; bad=0
mkdir -p $W; rm -f $W/*; pkill -f run_t.cjs; pkill tapd; sleep 1; "$D/net-up.sh"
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
SCP="sshpass -p moonlight scp -O $O"; $SCP $W/bin root@$IP: && $SCP root@$IP:bin $W/back; cmp $W/back $W/bin; ok "scp there and back" $? 0
$S 'sh -c "exit 7"'; ok "exit code" $? 7
$S 'cat /nothing' 2>/dev/null; ok "exit code of a failing command" $? 1
ok "wrong password refused" "$(sshpass -p wrong ssh $O -o NumberOfPasswordPrompts=1 root@$IP true 2>&1 | grep -c 'Permission denied')" 1
for i in 1 2; do ssh-keygen -q -t ed25519 -N '' -C "tester $i" -f $W/id$i; done; $S sshkey add < $W/id1.pub > /dev/null
K="ssh $O -o BatchMode=yes -o IdentitiesOnly=yes"; ok "login with a key" "$($K -i $W/id1 root@$IP echo in)" in
$K -i $W/id2 root@$IP true 2>/dev/null; ok "unknown key refused" $? 255
$S 'crash' >/dev/null 2>&1; ok "crash over SSH stays in its session" $? 139
# the emulator runs slower than real time, so wait for the clients, not for a fixed time
printf 'echo S1 $$; sleep 12; free; exit\n' | timeout 120 $S -tt > $W/s1 2>&1 & A=$!
printf 'echo S2 $$; ps; sleep 12; exit\n' | timeout 120 $S -tt > $W/s2 2>&1 & B=$!
until grep -aq 'S1 [0-9]' $W/s1 && grep -aq 'S2 [0-9]' $W/s2; do sleep 0.5; done
$S 'echo third' >/dev/null 2>&1; ok "third session refused" $? 255; wait $A $B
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
for i in 1 2 3 4 5; do $U/status > $W/p$i & P="$P $!"; done; wait $P; echo "five at once: $(cat $W/p? | grep -c free) answered"
[ -z "$SEVEN" ] || $U/digit --data-binary @$SEVEN
$S 'wifi; date; free; ps'
ok "ping" "$($S "ping -c 2 $GW" | grep -c 'time=')" 2; ok "names" "$($S 'nslookup pool.ntp.org' | grep -c "Address: $GW")" 1
(cd $W && exec python3 -m http.server 8123 --bind $GW > /dev/null 2>&1) & H=$!; sleep 1
$S "cd /tmp; wget -q http://$GW:8123/bin; cat bin; rm bin" | cmp - $W/bin; ok "wget" $? 0; $S "curl -s http://$GW:8123/bin" | cmp - $W/bin; ok "curl" $? 0; kill $H; pkill -f 'http.server 8123'
ok "the shell and the text tools" "$(python3 "$D/cases.py" script | $S 'cat > /tmp/cases; cd /tmp; sh cases 2>/dev/null' | diff - "$D/cases.out" | wc -l)" 0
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
for f in hello basics tricky; do ok "cc: $f.c" "$($S "cat > /tmp/t.c; cd /tmp; cc t.c -o t && ./t" < "$D/c/$f.c" 2>&1 | diff - "$D/c/$f.out" | wc -l)" 0; done
for f in first funcs more shared events; do ok "our language: $f" "$($S "cat > /tmp/t.lyne; cd /tmp; picolyne t.lyne; rm -f t t.c" < "$D/../picolyne/test/$f.lyne" 2>&1 | diff - "$D/../picolyne/test/$f.out" | wc -l)" 0; done
ok "tar, gzip, diff" "$($S 'cd /tmp; mkdir ta tb; cp /etc/profile /usr/share/moon.pgm ta; tar czf t.tgz ta; tar xzf t.tgz -C tb; diff tb/ta/profile ta/profile && cmp tb/ta/moon.pgm ta/moon.pgm && tar tzf t.tgz | wc -l; rm -r ta tb t.tgz')" 3
"$D/../kit/picobuild" "$D/fpu.c" -o $W/fpu > /dev/null; ok "floating-point registers of five programs" "$($S 'cat > /tmp/fpu; chmod +x /tmp/fpu; for i in 1 2 3 4 5; do /tmp/fpu $i 40 & done; wait; rm /tmp/fpu' < $W/fpu | grep -c ' 0 wrong')" 5
ok "awk" "$($S "awk '{ n += \$1; if (\$1 % 7 == 0) k[\$1 % 3]++ } END { print n, length(k), k[0] }'" < <(seq 1 5000))" "12502500 3 238"
ok "restart ends the session" "$(timeout 60 $S reboot 2>&1 | grep -c 'disconnect.*restarting')" 1
for i in $(seq 20); do sleep 2; R=$(timeout 30 $K -i $W/id1 root@$IP 'cat /root/bin' 2>/dev/null | cmp -s - $W/bin && echo same); [ "$R" ] && break; done
ok "back by itself, key and files kept" "$R" same
python3 "$D/net-check.py" pictures $IP 5; ok "random pictures right after a start" $? 0
[ -z "$RADIO" ] || { python3 "$D/net-check.py" name $IP; ok "still answers to pico.local" $? 0; }
exit $bad
