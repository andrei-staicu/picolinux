#!/bin/bash
# Runs the commands of docs/your-app.md as they stand there, on a board that test/dev/dev boot has started. The part with git and
# GitHub is not run; what has been fetched from the board goes through tools/mkrepo.py instead, as it will for the store.
D=$(cd "$(dirname "$0")/.." && pwd); bad=0; W=$(mktemp -d); IP=10.7.0.57; O="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR"
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
block() { awk -v k="\`\`\`sh $1" '$0 == k {on = 1; next} /^```/ {on = 0} on' "$D/docs/your-app.md"; }
ok "blocks for the board" "$(block board | wc -l)" 8
"$D/test/dev/dev" ssh 'rm -rf hello-you*'
ok "what they print" "$( { echo 'set -e'; block board; } | "$D/test/dev/dev" ssh sh 2>&1 | sed 's/: [0-9]* bytes//; s/ installed;.*/ installed/')" "hello-you/hello-you.lyne is the program, hello-you/pkg.txt says what the package is. Then: pkg make hello-you
Hello, Ana, from hello-you!
hello-you-1.0.tgz. pkg install hello-you-1.0.tgz
hello-you 1.0 installed
Hello, Ana, from hello-you!
/usr/local/bin/hello-you
hello-you removed"
mkdir $W/packages; (cd $W; c=$(block computer | sed "s|pico.local|$IP|; s|^scp |scp $O |"); eval "sshpass -p moonlight $c"); ok "fetched from the board" "$(ls $W/packages/hello-you | tr '\n' ' ')" "hello-you.lyne pkg.txt "
python3 "$D/tools/mkrepo.py" key $W/key > /dev/null; ok "and right for the store" "$(python3 "$D/tools/mkrepo.py" build $W/packages $W/out $W/key | grep -c 'hello-you-1.0.tgz: ')" 1
for w in $(sed -n 's/^| `\([a-z]*\) .*/\1/p' "$D/docs/your-app.md"); do grep -qE "(^|[^a-z])$w(\||\))" "$D/user/share/pkg.sh" || ok "the board knows '$w'" no yes; done
"$D/test/dev/dev" ssh 'rm -rf hello-you*'; rm -r $W; [ $bad = 0 ] && echo "all good"; exit $bad
