#!/bin/bash
# daily.sh ADDRESS: what people type every day, on a running board: trap, unzip, bc, find.., and backup and restore (the board starts again twice)
cd "$(dirname "$0")/.."; A=$1; bad=0; T=$(mktemp -d); ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="timeout 90 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=20 root@$A"
back() { for i in $(seq 40); do sleep 3; $S true 2> /dev/null && return; done; echo "FAIL the board does not come back"; exit 1; }
ok "trap: EXIT" "$($S 'trap "echo bye" EXIT; echo hi' | xargs)" "hi bye"
$S 'printf "%s\n" "trap \"echo caught; exit 3\" TERM INT" "trap \"rm /tmp/lock\" EXIT" "touch /tmp/lock" "while :; do sleep 1; done" > /tmp/t.sh'; ok "trap: a script that is stopped tidies up" "$($S 'sh /tmp/t.sh & sleep 2; ls /tmp/lock; kill $!; wait $!; echo $?; ls /tmp/lock 2>&1 | grep -c "No such"' | xargs)" "/tmp/lock caught 3 1"
mkdir $T/z; seq 3000 > $T/z/n; head -c 40000 /dev/urandom > $T/z/r; mkdir $T/z/d; echo hello > "$T/z/d/a b"; (cd $T/z; python3 -c "
import os, zipfile; z = zipfile.ZipFile('../x.zip', 'w', zipfile.ZIP_DEFLATED)
for f in ('n', 'r', 'd/a b'): z.write(f)"); $S 'cat > /tmp/x.zip' < $T/x.zip
ok "unzip" "$($S 'cd /tmp; unzip -q x.zip -d un; cd un; md5sum n r "d/a b"')" "$(cd $T/z; md5sum n r 'd/a b')"; ok "unzip: one file" "$($S "unzip -p /tmp/x.zip 'd/*'")" hello
ok "bc" "$($S "bc '2 * (3 + 4)'; echo 'scale=2; 10/4; sqrt(2)' | bc -l; bc 2^10" | xargs)" "14 2.50 1.41 1024"
ok "find -o, ( )" "$($S "cd /tmp/un; find . \\( -name n -o -name r \\) -type f | sort" | xargs)" "./n ./r"; ok "file" "$($S 'file -b /bin/ls /tmp/x.zip /tmp/un /etc/passwd' | xargs)" "program for this board Zip archive directory ASCII text"
ok "{ } [[ ]] (( ))" "$($S 'echo {1..3}{a,b}; [[ $HOSTNAME == p* && 5 -gt 3 ]] && echo yes; for ((i = 0; i < 3; i++)); do echo $i; done' | xargs)" "1a 1b 2a 2b 3a 3b yes 0 1 2"
ok "long options" "$($S 'ls --all /etc/init.d | xargs; head --lines=1 /etc/passwd; sort --reverse --numeric-sort /tmp/un/n | head -1; du --max-depth=0 /etc | cut -f2' | xargs)" ". .. root:x:0:0:root:/root:/bin/sh 3000 /etc"
ok "options behind the names" "$($S 'cd /tmp; touch a b; ls a b -1; rm a b -f; echo aba | grep a -o | wc -l; seq 3 > c; sort c -r -n | xargs; rm c' | xargs)" "a b 2 3 2 1"
ok "what is not here has a hint" "$($S 'git clone x 2>&1; python3 2>&1' | grep -c 'git archive\|picolyne')" 2; ok "nc -z" "$($S "nc -z ${2:-10.7.0.1} 1; echo \$?" | xargs)" "${2:-10.7.0.1} port 1 is closed 1"
$S 'rm -rf /tmp/un /tmp/x.zip /tmp/t.sh; adduser ana > /dev/null; mkdir -p /root/deep/er; cat > /root/deep/er/bin; chmod 640 /root/deep/er/bin; echo mine > /home/ana/x; chown ana:ana /home/ana/x; ln -s deep /root/link; echo "* * * * *  true" | crontab -; echo first > /root/when' < $T/z/r
$S backup > $T/b.tgz; ok "backup" $? 0; ok "backup FILE" "$($S 'backup /root/b.tgz 2>&1; tar tzf /root/b.tgz | grep -c b.tgz; rm /root/b.tgz' | cut -c1-60 | tail -1)" 0; ok "any computer can read it" "$(tar tzf $T/b.tgz > $T/list && grep -c '^picolinux-backup$\|^data/etc/passwd$\|^data/root/deep/er/bin$' $T/list)" 3; ok "and has the same bytes" "$(tar xzOf $T/b.tgz data/root/deep/er/bin | md5sum)" "$(md5sum < $T/z/r)"
echo "     $(stat -c %s $T/b.tgz) bytes for $($S 'du -s /data | cut -f1') KB"
ok "restore -n" "$($S restore -n < $T/b.tgz | tail -1 | grep -o 'Complete and undamaged')" "Complete and undamaged"
$S 'echo second > /root/when; echo x > /root/later; rm -r /root/deep; echo hacked > /home/ana/x; crontab -r; rm /root/link'
head -c 30000 $T/b.tgz > $T/half; ok "half of it" "$($S restore < $T/half 2>&1 | grep -c 'damaged, or not complete\|Nothing was changed')" 2; python3 -c "
b = bytearray(open('$T/b.tgz', 'rb').read()); b[len(b) // 2] ^= 4; open('$T/bad', 'wb').write(b)"; ok "one wrong bit" "$($S restore < $T/bad 2>&1 | grep -c 'Nothing was changed')" 1
ok "something else" "$($S restore < $T/x.zip 2>&1 | head -1)" "restore: this is no backup of PicoLinux"; tar czf $T/o.tgz -C $T/z n; ok "another archive" "$($S restore < $T/o.tgz 2>&1 | head -1)" "restore: this is no backup of PicoLinux"; ok "nothing was changed" "$($S 'cat /root/when /home/ana/x; ls -d /data/.rest* 2> /dev/null' | xargs)" "second hacked"
look() { $S 'cat /root/when; md5sum < /root/deep/er/bin; ls -l /root/deep/er/bin /home/ana/x | awk "{ print \$1, \$3 }" | xargs; cat /home/ana/x; readlink /root/link; crontab -l; stat /root | grep -c "0700"; ls -A /data | grep -c rest' | xargs; }; want="first $(md5sum < $T/z/r) -rw-r----- root -rw-r--r-- ana mine deep * * * * * true 1 0"
$S restore < $T/b.tgz > $T/said 2>&1; ok "restore" "$(grep -c 'starts again' $T/said)" 1; back; set -f; ok "everything is back" "$(echo $(look))" "$(echo $want)"; ok "what came later is gone" "$($S 'ls /root/later 2>&1' | grep -c 'No such')" 1
$S 'echo third > /root/when; rm -r /root/deep; echo x > /root/later'; $S restore -f < $T/b.tgz > $T/said 2>&1; back; ok "restore -f" "$(echo $(look)) $($S cat /root/later)" "$(echo $want) x"
$S 'crontab -r; deluser ana; rm -rf /home/ana /root/deep /root/link /root/when /root/later' > /dev/null; rm -r $T; exit $bad
