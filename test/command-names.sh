#!/bin/bash
# A command of your own in the system: whose function has an underscore in its name, or whose own name has a hyphen. In a copy of the
# sources, once with user/build.sh and once with test/pc.sh, where it also runs. As root, after test/dev/setup.sh.
D=$(cd "$(dirname "$0")/.." && pwd); W=$(mktemp -d); bad=0
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: got '$2', expected '$3'"; bad=1; fi; }
mkdir $W/p; tar c -C "$D" --exclude=.git --exclude=docs --exclude=./build/boot --exclude=./build/root . | tar x -C $W/p; cd $W/p
echo 'int hippy_app_main(int c, char **v) { ps("hello from "); ps(v[0]); ps("\n"); return 0; }' >> user/usual.c
grep -n '^A("free"' user/tools.c > /dev/null || { echo "user/tools.c has changed"; exit 1; }
sed -i 's/^A("free"/A("hippy-app", hippy_app_main, "|a test") A("hippy", hippy_app_main, "|a test") &/' user/tools.c
grep -q 'int free_main' user/pico.h && sed -i 's/int free_main/int hippy_app_main(int c, char **v); &/' user/pico.h || sed -i '0,/^#include "pico.h"/s//&\nint hippy_app_main(int c, char **v);/' user/tools.c
export VERSION=0.0; for d in -desktop ""; do DESKTOP=$d user/build.sh > $W/log 2>&1 || { tail -5 $W/log; bad=1; }; ok "user/build.sh${d:+, desktop}" "$(cd build/root/bin; ls hippy hippy-app | tr '\n' ' ')" "hippy hippy-app "; done
ok "the C compiler and PicoLyne are still programs of their own" "$(cd build/root/bin; for x in cc picolyne; do [ $x -ef sh ] && echo $x; done)" ""
test/pc.sh $W/pc > $W/log 2>&1 || tail -5 $W/log; ok "they run" "$($W/pc/run.sh -c 'hippy-app; hippy')" "hello from hippy-app
hello from hippy"
umount $W/pc/r/proc $W/pc/r/dev/pts 2> /dev/null; cd /; mountpoint -q $W/pc/r/proc || rm -rf $W; [ $bad = 0 ] && echo "all good"; exit $bad
