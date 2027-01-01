#!/bin/bash
# `pkg new` and `pkg make`: a package begun, packed, installed, run and removed where it was made; wrong names and recipes; no room.
#   test/pkg-new.sh RUN..      RUN.. takes a command as its last word: DIR/run.sh -c (test/pc.sh), or test/dev/dev ssh with a board
D=$(cd "$(dirname "$0")/.." && pwd); bad=0; W=$(mktemp -d); run() { "${RUN[@]}" "cd /root/try && { $1; }" 2>&1 | tr -d '\r'; }; RUN=("$@")
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
"${RUN[@]}" 'rm -rf /root/try; mkdir /root/try'
for k in lyne c sh; do
	ok "$k: begun, packed, installed, run" "$(run "pkg new my-$k $([ $k = lyne ] || echo $k) > /dev/null; pkg make my-$k | sed 's/: [0-9]* bytes//'; pkg install my-$k-1.0.tgz | cut -d';' -f1; my-$k; my-$k Ana; pkg files my-$k; ls -A my-$k")" "my-$k-1.0.tgz. pkg install my-$k-1.0.tgz
my-$k 1.0 installed
Hello, you, from my-$k!
Hello, Ana, from my-$k!
/usr/local/bin/my-$k
my-$k.$k
pkg.txt"
	run "cat my-$k/my-$k.$k" > $W/p; mkdir -p $W/in/my-$k; cp $W/p $W/in/my-$k/my-$k.$k; run "cat my-$k/pkg.txt" > $W/in/my-$k/pkg.txt
	ok "$k: removed" "$(run "pkg remove my-$k; ls /usr/local/bin | grep -c my-")" "my-$k removed
0"
done
ok "a module: begun, packed, installed, imported, removed" "$(run 'pkg new good_day lib > /dev/null; pkg make good_day | sed "s/: [0-9]* bytes//"; pkg install good_day-1.0.tgz | cut -d";" -f1; printf "import good_day\nprint good_day.hello(\"Ana\")\n" > m.lyne; picolyne m.lyne; pkg remove good_day; picolyne m.lyne 2>&1 | head -1 | grep -o "there is no good_day.lyne\|pkg install good_day"')" "good_day-1.0.tgz. pkg install good_day-1.0.tgz
good_day 1.0 installed
Hello, Ana, from good_day!
good_day removed
there is no good_day.lyne
pkg install good_day"
ok "a module that cannot be imported, or does not compile" "$(run 'pkg new my-mod lib; pkg new mod2 lib > /dev/null; echo "def (" > mod2/mod2.lyne; pkg make mod2 2>&1 > /dev/null | tail -1; rm -rf mod2')" "pkg: my-mod: import needs a name of letters, digits and _
pkg: mod2.lyne does not compile"
python3 "$D/tools/mkrepo.py" key $W/key > /dev/null; ok "the same folders make a repository on a computer" "$(python3 "$D/tools/mkrepo.py" build $W/in $W/out $W/key | grep -c 'tgz: ')" 3
ok "a new version over the old" "$(run "pkg make my-sh > /dev/null; pkg install my-sh-1.0.tgz > /dev/null; sed -i 's/Hello/Bye/' my-sh/my-sh.sh; sed -i 's/^version.*/version 1.1/' my-sh/pkg.txt; pkg make my-sh > /dev/null; pkg install my-sh-1.1.tgz | cut -d';' -f1; my-sh; pkg remove my-sh")" "my-sh 1.1 installed
Bye, you, from my-sh!
my-sh removed"
run 'pkg new full; echo data > full/a.txt; printf "file a.txt share/full/deep/a.txt\nbin full.lyne as other\n# a remark\n\nneeds my-c, my-sh" >> full/pkg.txt' > /dev/null
ok "files, another name, needs, no last newline" "$(run 'pkg make full > /dev/null; tar tzf full-1.0.tgz | grep -v "/$" | sort; tar xzOf full-1.0.tgz .pkg')" ".pkg
bin/full
bin/other
share/full/deep/a.txt
full 1.0 my-c my-sh
Says hello"
ok "from inside the folder" "$(run 'cd full && pkg make . | cut -d: -f1')" "full-1.0.tgz"
for x in "" ../up a/b -x .hidden 'a b' 'a;id' '$(id)' "$(printf 'x%.0s' $(seq 32))" picolinux-x ls; do ok "the name '$x' is refused" "$(run "pkg new '$x' > /dev/null 2>&1; echo \$?; ls -d /root/up x* pico* 2>/dev/null")" 1; done
ok "31 letters are a name" "$(run "pkg new $(printf 'y%.0s' $(seq 31)) > /dev/null; echo \$?")" 0
ok "nothing is written over" "$(run 'pkg new full')" "pkg: full is here already"
ok "another language" "$(run 'pkg new z rust; ls -d z' | head -1)" "pkg: rust: lyne, c, sh or lib"
ok "sh -n reads and does not run" "$(run 'printf "touch ran\necho \$(touch ran)\nf() { touch ran; }\nfor i in 1 2; do touch ran; done\ncat <<X\n\$(touch ran)\nX\ntouch ran &\n" > s; sh -n s; echo $?; ls ran 2> /dev/null; sh -nc "if"; echo $?; sh -n -c "touch ran | cat"; echo $?; ls ran 2> /dev/null; echo end')" "0
sh: syntax error near ''
2
0
end"
wrong() { ok "$1" "$(run "rm -rf odd odd-*; pkg new odd $4 > /dev/null; $2; pkg make odd > /dev/null 2> e; echo \$?; tail -1 e; ls -A odd | grep -c make; ls odd-* 2> /dev/null")" "1
$3
0"; }
wrong "a mistake in PicoLyne" "echo 'print (' > odd/odd.lyne" "pkg: odd.lyne does not compile"; wrong "a mistake in C" "echo 'int main( {' > odd/odd.c" "pkg: odd.c does not compile" c; wrong "a mistake in the shell" "echo 'if' > odd/odd.sh" "pkg: odd.sh has a mistake" sh
wrong "no version" "sed -i /version/d odd/pkg.txt" "pkg: pkg.txt needs a version, such as 1.0"; wrong "a version that leads elsewhere" "sed -i 's,^version.*,version 1/../../x,' odd/pkg.txt" "pkg: pkg.txt: version 1/../../x"
wrong "no text" "sed -i /text/d odd/pkg.txt" "pkg: pkg.txt needs a text: what it does, in one line"; wrong "no files" "sed -i /bin/d odd/pkg.txt" "pkg: pkg.txt names no files"; wrong "a file that is missing" "echo 'file no share/no' >> odd/pkg.txt" "pkg: odd/no is not there"
wrong "a place outside" "echo 'file pkg.txt share/../../../etc/x' >> odd/pkg.txt" "pkg: pkg.txt: 'share/../../../etc/x' has to be a place inside the package"; wrong "a word that is none" "echo 'colour red' >> odd/pkg.txt" "pkg: pkg.txt: what is 'colour'?"
wrong "a bar in the text" "sed -i 's/^text.*/text a | b/' odd/pkg.txt" "pkg: pkg.txt: text may not have a |"; wrong "another kind" "sed -i 's/^kind.*/kind fish/' odd/pkg.txt" "pkg: pkg.txt: kind is game, ai, robot, web, home or tool"; wrong "Rust" "echo x > odd/a.rs; echo bin a.rs >> odd/pkg.txt" "pkg: a.rs: C++ and Rust are compiled on a computer, with tools/mkrepo.py"
ok "no folder" "$(run 'pkg make nothing')" "pkg: nothing/pkg.txt is not there; pkg new NAME makes one"
if [ "$BOARD" ]; then	# /data full: 24 KB of a file that does not pack, and no room for it
	run 'rm -rf odd odd-*; pkg new odd > /dev/null; head -c 24000 /dev/urandom > odd/r; echo "file r share/odd/r" >> odd/pkg.txt; cat /dev/urandom > /data/fill 2> /dev/null; sync' > /dev/null
	ok "no room: a message, and nothing half" "$(run 'pkg make odd > /dev/null 2>&1; echo $?; ls -A odd | grep -c make; ls odd-* 2> /dev/null; rm /data/fill; sync; pkg make odd | cut -d: -f1')" "1
0
odd-1.0.tgz"
	ok "somebody else than root" "$("${RUN[@]}" 'adduser maker > /dev/null 2>&1; su maker -c "cd; pkg new mine > /dev/null; pkg make mine | cut -d: -f1"' 2>&1 | tail -1)" "mine-1.0.tgz"
fi
"${RUN[@]}" 'rm -rf /root/try'; rm -r $W; [ $bad = 0 ] && echo "all good"; exit $bad
