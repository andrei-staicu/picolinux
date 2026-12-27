#!/usr/bin/env python3
"""prof.py PROFILE ELF.. [-n LINES]: the profile that test/run.ts writes with PROF=file, by function. Programs of the image (build/sh.elf) are
linked at 0; where they lie in flash is looked up in build/picolinux.bin."""
import bisect, subprocess, sys
a = sys.argv[1:]; lines = int(a.pop(a.index('-n') + 1)) if '-n' in a else 45
if '-n' in a: a.remove('-n')
syms = []
image = open('build/picolinux.bin', 'rb').read()
for f in a[1:]:
    base = 0
    if f.startswith('build/') and '/boot/' not in f and 'libc' not in f:
        raw = subprocess.run(['arm-none-eabi-objcopy', '-O', 'binary', '-j', '.text', f, '/dev/stdout'], capture_output=True).stdout
        base = image.find(raw[4096:4160]) - 4096 + 0x10000000 if len(raw) > 4200 else 0
    for l in subprocess.run(['arm-none-eabi-nm', '-C', f], capture_output=True, text=True).stdout.splitlines():
        w = l.split(None, 2)
        if len(w) == 3 and w[1] in 'tTwW' and not w[2].startswith('$'): syms.append(((int(w[0], 16) & ~1) + base, w[2]))
syms.sort(); keys = [s[0] for s in syms]; total = {}; every = 0
for l in open(a[0]):
    p, n = l.split(); p, n = int(p, 16), int(n); i = bisect.bisect_right(keys, p) - 1; every += n
    name = syms[i][1] if i >= 0 and p - syms[i][0] < 20000 else 'at %x..' % (p >> 12); total[name] = total.get(name, 0) + n
print(f'{every} cycles')
for name, n in sorted(total.items(), key=lambda x: -x[1])[:lines]: print(f'{n:10d} {100 * n / every:5.1f}%  {name}')
