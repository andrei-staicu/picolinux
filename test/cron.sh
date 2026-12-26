#!/bin/bash
# The timetable of init against a simple model in Python: cron.sh ROOT, the directory of test/pc.sh
D=$(cd "$(dirname "$0")/.." && pwd); O=$1; cat > "$O/cron.c" <<'S'
#include "init.c"
const struct applet applets[1];
int cmain2(void) { char l[200]; u32 n = 0; while (sys(NR_read, 0, l + n, 1) == 1) { if (l[n] != '\n') { n++; continue; } l[n] = 0; n = 0; { const char *q; struct when w; u32 t = num(l, &q); q++; when(t, "UTC0", &w); pf("%d %s\n", due(&q, &w, 0), q); } } flush(); return 0; }
S
sed 's/bl  cmain/bl  cmain2/' "$O/start.S" > "$O/cronstart.S"
arm-none-eabi-gcc -march=armv7-a -mthumb -mfloat-abi=soft -Os -ffreestanding -fno-builtin -nostdlib -static -fomit-frame-pointer -DVERSION='"t"' -ffunction-sections -Wl,--gc-sections,-Ttext=0x10000 -w -I"$D/user" -o "$O/cron" "$O/cronstart.S" "$O/exec.c" "$O/cron.c" "$D/user/lib.c" "$D/user/ctl.c" -lgcc || exit 1
python3 - "$O/cron" <<'P'
import calendar, random, subprocess, sys, time
r = random.Random(3); M = 'jan feb mar apr may jun jul aug sep oct nov dec'.split(); W = 'sun mon tue wed thu fri sat'.split()
def field(lo, hi, names=None):
    out, s = [], set()
    if r.random() < .45: k = r.choice([1, 1, 2, 5, 10]); return ('*' if k == 1 else f'*/{k}'), set(range(lo, hi + 1, k))
    for _ in range(r.randint(1, 3)):
        a = r.randint(lo, hi); n = lambda x, end=0: r.choice([names[x - lo], names[x - lo].upper()]) if names and x - lo < len(names) and (x < 7 or lo or end and a) and r.random() < .5 else str(x)
        if r.random() < .5: out.append(n(a)); s.add(a)
        else:
            b = r.randint(a, hi); k = r.choice([1, 1, 2, 3]); out.append(f'{n(a)}-{n(b, 1)}' + ('' if k == 1 else f'/{k}')); s |= set(range(a, b + 1, k))
    return ','.join(out), s
q, want = [], []
def ask(t, spec, hit): q.append(f'{t} {spec} do it\n'); want.append(f'{int(hit)}' + (' do it' if True else ''))
for i in range(40000):
    f = [field(0, 59), field(0, 23), field(1, 31), field(1, 12, M), field(0, 7, W + ['sun'])]; t = r.randint(1700000000, 1900000000) // 60 * 60
    if i % 2:	# make hits likely
        f[0] = ('*', set(range(60))); f[1] = ('*', set(range(24)))
    g = time.gmtime(t); wd = (g.tm_wday + 1) % 7; w = {x % 7 for x in f[4][1]}; dom, dow = g.tm_mday in f[2][1], wd in w
    day = dom or dow if f[2][0][0] != '*' and f[4][0][0] != '*' else dom and dow
    ask(t, r.choice([' ', '\t', '  ']).join(x[0] for x in f), g.tm_min in f[0][1] and g.tm_hour in f[1][1] and g.tm_mon in f[3][1] and day)
for name, h in (('@hourly', lambda g: g.tm_min == 0), ('@daily', lambda g: g.tm_min == g.tm_hour == 0), ('@midnight', lambda g: g.tm_min == g.tm_hour == 0), ('@weekly', lambda g: g.tm_min == g.tm_hour == 0 and g.tm_wday == 6), ('@monthly', lambda g: g.tm_min == g.tm_hour == 0 and g.tm_mday == 1), ('@yearly', lambda g: g.tm_min == g.tm_hour == 0 and g.tm_yday == 1)):
    for t in range(1798761600 - 86400 * 40, 1798761600 + 86400 * 40, 1800): ask(t, name, h(time.gmtime(t)))
o = subprocess.run(['qemu-arm', sys.argv[1]], input=''.join(q), capture_output=True, text=True).stdout.split('\n'); bad = [(a, b, c) for a, b, c in zip(q, want, o) if c != b and not (b[0] == '0' == c[:1])]
bad += [('garbage', '0', x) for x in subprocess.run(['qemu-arm', sys.argv[1]], input=''.join(f'1700000000 {s}\n' for s in ('', 'x', '* * *', '60- * * * * a', '*/0 * * * * a', '-1 * * * * a', '1,, * * * * a', '# * * * *', 'MAILTO=x')), capture_output=True, text=True).stdout.split('\n') if x[:1] == '1']
for b in bad[:5]: print(b)
print(len(q), 'times,', sum(w[0] == '1' for w in want), 'due,', len(bad), 'wrong,', len(o) - 1, 'answers'); sys.exit(bool(bad) or len(o) - 1 != len(q))
P
