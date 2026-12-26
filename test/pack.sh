#!/bin/bash
# tar, gzip and diff against the ones of the PC, in the chroot of test/pc.sh: pack.sh ROOT RUN.sh
D=$(cd "$(dirname "$0")/.." && pwd); R=$1; RUN=$2; W=$(mktemp -d "$R/tmp/packXXXX") || exit 1; chmod 755 "$W"; cd "$W"; N=/tmp/$(basename "$W")
long=$(printf 'd%.0s' $(seq 60)); mkdir -p a/b/c "a/$long"; cp "$D"/user/*.c a/; cp "$D"/docs/*.png a/b/; ln -s ../x a/b/link; echo q > "a/$long/$(printf 'e%.0s' $(seq 60))"; : > a/empty; chmod 755 a/net.c; tar czf gnu.tgz a; tar cf gnu.tar a
"$RUN" -c "cd $N; tar czf my.tgz a; tar cf my.tar a; mkdir x1 x2 x3; tar xzf gnu.tgz -C x1; tar xf gnu.tar -C x2; tar xf my.tgz -C x3; tar xOf my.tar a/pack.c | cmp - a/pack.c && echo one file ok; tar tzf gnu.tgz > l1; tar tf my.tar > l2
tar tf my.tar nothing; echo \$?; gzip -kv a/sh.c; zcat a/sh.c.gz | cmp - a/sh.c && echo zcat ok; head -c 30000 my.tgz | tar tz > /dev/null; echo \$?; tar xf a/sh.c; echo \$?; seq 1 9 | gzip | gunzip | tail -1; echo x | gunzip; gzip a/lib.c; ls a/lib*; gunzip a/lib.c.gz; ls a/lib*; tar tvf gnu.tar a/net.c a/b/link"
unlink a/sh.c.gz; for i in x1 x2 x3; do diff --no-dereference -r a $i/a > /dev/null && echo "$i ok"; done; mkdir y; tar xzf my.tgz -C y && diff --no-dereference -r a y/a > /dev/null && echo "unpacked by GNU ok"; sort l1 | sed 's,/$,,' > m1; sort l2 | sed 's,/$,,' > m2; cmp m1 m2 && echo list ok; [ "$(stat -c %a%Y x3/a/net.c)" = "$(stat -c %a%Y a/net.c)" ] && echo mode and time ok; ls -l gnu.tgz my.tgz | awk '{print $5, $9}'
python3 - <<'P'
import random
r = random.Random(5)
for i in range(60):
    a = [r.choice(['alpha', 'beta', 'gamma', 'x y', '', 'delta %d' % r.randrange(9)]) for _ in range(r.randrange(0, 60))]; b = list(a)
    for _ in range(r.randrange(0, 9)):
        k = r.randrange(0, len(b) + 1); q = r.random()
        if q < .4: b.insert(k, 'new %d' % r.randrange(5))
        elif q < .8 and k < len(b): del b[k]
        elif k < len(b): b[k] = 'changed'
    for n, l in (('A', a), ('B', b)): open('%s%d' % (n, i), 'w').write('\n'.join(l) + ('\n' if l and r.random() < .9 else ''))
P
"$RUN" -c "cd $N; i=0; while [ \$i -lt 60 ]; do diff -u A\$i B\$i > u\$i; diff A\$i B\$i > n\$i; i=\$((i+1)); done"
ok=0; same=0; for i in $(seq 0 59); do cp A$i P; if [ -s u$i ]; then patch -s P u$i > /dev/null; fi; cmp -s P B$i && ok=$((ok+1)) || echo "u$i wrong"; diff A$i B$i > g; cmp -s g n$i && same=$((same+1)); done; echo "$ok of 60 patches right, $same the same as GNU"
