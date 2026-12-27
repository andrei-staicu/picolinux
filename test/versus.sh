#!/bin/bash
# PicoLyne against gcc, on the simulated board. test/versus.sh [IMAGE]
cd "$(dirname "$0")/.."; T=$(mktemp -d); [ -z "$1" ] || test/dev/dev boot "$1" > /dev/null || exit 1
for O in O2 O3; do python3 kit/picobuild -$O test/c/versus.c -o $T/$O > /dev/null || exit 1; test/dev/dev ssh "cat > /tmp/$O; chmod +x /tmp/$O; /tmp/$O; /tmp/$O; /tmp/$O" < $T/$O > $T/$O.txt; done
test/dev/dev ssh 'cat > /tmp/v.lyne; picolyne -o /tmp/v /tmp/v.lyne && /tmp/v && /tmp/v && /tmp/v; rm /tmp/v /tmp/v.lyne' < picolyne/test/versus.lyne > $T/lyne.txt
python3 - $T <<'P'
import sys
r = {}
for k in ('lyne', 'O2', 'O3'):	# the best of three runs: now and then the clock interrupts one
    a = [l.split() for l in open(f'{sys.argv[1]}/{k}.txt')]; n = len(a) // 3; r[k] = [min(a[i::n], key=lambda x: int(x[1])) for i in range(n)]
print('%-8s %9s %9s %9s   %s' % ('', 'PicoLyne', 'gcc -O2', 'gcc -O3', 'PicoLyne / -O2'))
for a, b, c in zip(r['lyne'], r['O2'], r['O3']): print('%-8s %9s %9s %9s   %.2f%s' % (a[0], a[1], b[1], c[1], int(a[1]) / int(b[1]), '' if abs(float(a[2]) - float(b[2])) < 1e-3 * abs(float(b[2])) + 1e-6 else '   DIFFERENT RESULT %s %s' % (a[2], b[2])))
P
rm -r $T
