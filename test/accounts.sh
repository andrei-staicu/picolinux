#!/bin/bash
# accounts.sh ADDRESS: what ordinary users may and may not do, and what pages may, on a running board
cd "$(dirname "$0")/.."; bad=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="timeout 60 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$1"; T=$(mktemp -d)
$S 'deluser ana; deluser bob; rm -r /home/ana /home/bob; adduser ana; adduser --no-pins bob' > /dev/null 2>&1
ok "id of a user with pins" "$($S 'id ana')" "uid=1000(ana) gid=1000(ana) groups=1000(ana),997(gpio)"
ok "without" "$($S 'su - bob -c "id; pwd; whoami"' | xargs)" "uid=1001(bob) gid=1001(bob) groups=1001(bob) /home/bob bob"
ok "files belong to who makes them" "$($S 'su - ana -c "echo hi > x; ls -l x"' | awk '{ print $1, $3, $4 }')" "-rw-r--r-- ana ana"
for c in "cat /etc/wifi" "cat /etc/ssh_password" "echo x >> /etc/profile" "echo x > /home/ana/y" "ls /root" "kill -9 1" "reboot" "hostname x" "service" "passwd < /dev/null" "wifi off" "web on" "cat /dev/hvc1" "date -s 2020-01-01" "mount" "su - ana -c id" "sudo id" "adduser eve" "chown bob /home/ana/x" "rm /home/ana/x" "echo x > /dev/kmsg" "echo x > /etc/crontabs/root" "sshkey"; do
	r=$($S "su - bob -c '$c' > /tmp/o 2>&1; echo \$?"); case "$c" in mount|sshkey) continue;; esac; [ "$r" != 0 ] && echo "ok   bob cannot: $c" || { echo "FAIL bob can: $c, $($S 'head -3 /tmp/o')"; bad=1; }; done
ok "bob's pins" "$($S 'su - bob -c "gpio 15 1; echo \$?; temp > /dev/null; echo \$?"' | sed "s,^temp: .*,," | grep -v gpio: | xargs)" "1 1"
ok "ana's pins" "$($S 'su - ana -c "gpio 15 1; temp > /dev/null; echo \$?"' | tail -1)" 0
ok "a user compiles and runs" "$($S 'su - bob -c "echo print 6 \* 7 > a.lyne; picolyne a.lyne; cp /usr/share/examples/life.c .; cc hello.c 2> /dev/null | head -1"' | head -1)" 42
ok "and calls other computers" "$($S 'su - bob -c "ping -c 1 '"${1%.*}.1"' | grep -c time="')" 1
ok "ps names them" "$($S 'su - bob -c "sleep 3" & sleep 1; ps aux | grep "[s]leep 3" | tail -1' | awk '{ print $1 }')" bob
$S 'mkdir -p www; printf "#!/bin/sh\nid -un; cat /etc/wifi 2> /dev/null; echo x > y 2> /dev/null; ls y 2> /dev/null; echo end\n" > www/who.cgi; chmod 755 www/who.cgi; cp www/who.cgi www/own.cgi; chmod 4755 www/own.cgi; printf "#!/bin/sh\nid -un\n" > www/own.cgi; web on' > /dev/null
ok "a page is www, reads no password and writes nothing" "$(curl -s -m 60 http://$1/who.cgi | xargs)" "www end"
ok "its errors are in dmesg" "$($S 'dmesg | grep -c "y: Permission denied"')" 1
ok "a page with u+s belongs to its owner" "$(curl -s -m 60 http://$1/own.cgi | xargs)" root
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18"}}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"run_command","arguments":{"command":"id -un; cat /etc/wifi"}}}' > $T/in
ok "an AI model as a user" "$( cat $T/in | $S "su - bob -c mcp" | grep -c 'bob.ncat: /etc/wifi: Permission denied')" 1
# what 1.11 still let them do
ok "a user does not say where the oscilloscope writes" "$($S 'su - bob -c "echo -n scope 0 100000 7 | cat > /dev/pico; echo \$?"' 2>&1)" 0
ok "nor opens a terminal where he has made a call before" "$($S 'su - bob -c "nc '"${1%.*}.1"' 9; sleep 1; for i in 1 2 3 4 5 6 7 8; do : < /dev/hvc\$i && echo open \$i; done"' | grep open)" ""
$S 'mkdir -p /home/bob/www; cd /home/bob/www; echo mine > a.txt; ln -s /etc/wifi w.txt; ln -s /etc e; printf "#!/bin/sh\nid -un; head -c 3 /etc/wifi 2> /dev/null; echo end\n" > p.cgi; chmod 755 p.cgi; cp p.cgi /root/www/bob.cgi; cd; chown -R bob:bob /home/bob/www www/bob.cgi; chmod 4755 www/bob.cgi; ln -s /home/bob/www www/bob'
ok "a page with u+s that belongs to a user has his rights, not those of root" "$(curl -s -m 60 http://$1/bob.cgi | xargs)" "bob end"
ok "a user's folder among the pages: files, programs, links of his" "$(curl -s -m 60 http://$1/bob/a.txt http://$1/bob/p.cgi | xargs) $(for f in w.txt e/wifi; do curl -s -m 60 -o /dev/null -w '%{http_code} ' http://$1/bob/$f; done)" "mine bob end 404 404 "
$S 'echo "print output(\"echo hi\")" > /tmp/t.lyne'
ok "links of a user in /tmp catch nothing that root writes" "$($S 'P=$$; su - bob -c "i=$((P + 20)); while [ \$i -lt $((P + 30)) ]; do ln -s /etc/oops /tmp/.pl\$i; ln -s /etc/oops /tmp/run\$i; i=\$((i + 1)); done"; picolyne /tmp/t.lyne; ls /etc/oops 2> /dev/null; rm -f /etc/oops; for i in /tmp/.pl* /tmp/run*; do rm -f $i; done')" hi
python3 - > $T/l.tar <<'P'
import io, sys, tarfile
t = tarfile.open(fileobj=sys.stdout.buffer, mode='w|'); i = tarfile.TarInfo('l'); i.type = tarfile.SYMTYPE; i.linkname = '/etc'; t.addfile(i); i = tarfile.TarInfo('l/oops'); i.size = 2; t.addfile(i, io.BytesIO(b'x\n')); i = tarfile.TarInfo('good'); i.size = 2; t.addfile(i, io.BytesIO(b'y\n')); t.close()
P
ok "an archive does not write through a link that it brings" "$($S 'mkdir /tmp/ta; tar x -C /tmp/ta 2> /dev/null; cat /tmp/ta/good; ls /etc/oops 2> /dev/null; rm -r /tmp/ta; rm -f /etc/oops' < $T/l.tar)" y
ok "a user removed" "$($S 'deluser ana > /dev/null; id ana 2>&1; grep -c ana /etc/group')" "id: ana: No such file or directory
0"
$S 'deluser bob > /dev/null; rm -r /home/ana /home/bob www/who.cgi www/own.cgi www/bob www/bob.cgi /tmp/o /tmp/t.lyne' > /dev/null 2>&1; rm -r $T; exit $bad
