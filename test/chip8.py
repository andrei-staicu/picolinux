#!/usr/bin/env python3
"""The package chip8: the test programs of Timendus, whose screens say for every instruction whether it is right; then a second emulator, in
Python, which has to give the same picture for all CHIP-8 programs of the community archive, with the same keys.
chip8.py RUN.sh ROOT, or chip8.py board. Fetches both collections from GitHub into ~/.cache/picolinux once; nothing of them is in this repository."""
import os, random, subprocess, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from play import *
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = sys.argv[1] == 'board'; C = os.path.expanduser('~/.cache/picolinux'); os.makedirs(C, exist_ok=True)
for n, u, h in (('chip8-test-suite', 'Timendus', 'ab58fc1ff757972f7822249830ef59eab135cc85'), ('chip8Archive', 'JohnEarnest', '761e3ffc63f43e6a849e80714122feff2afca208')):
    if not os.path.exists(f'{C}/{n}'): subprocess.run(f'git init -q {C}/{n} && cd {C}/{n} && git fetch -q --depth 1 https://github.com/{u}/{n} {h} && git checkout -q FETCH_HEAD', shell=True, check=True)
subprocess.run([sys.executable, D + '/kit/picobuild', D + '/packages/chip8/chip8.c', '-o', '/tmp/chip8.flat'], check=True, stdout=subprocess.DEVNULL); sh = [x for x in BOARD if x != '-tt']
def put(f, to):
    if B: subprocess.run(sh + [f'mkdir -p $(dirname {to}); cat > {to}; chmod 755 {to}'], stdin=open(f, 'rb'), check=True)
    else: os.makedirs(os.path.dirname(sys.argv[2] + to), exist_ok=True); subprocess.run(['cp', f, sys.argv[2] + to], check=True); os.chmod(sys.argv[2] + to, 0o755)
put('/tmp/chip8.flat', '/tmp/chip8'); cmd = (lambda a: BOARD + ['/tmp/chip8 ' + a]) if B else (lambda a: [sys.argv[1], '-c', '/lib/flat /tmp/chip8 ' + a])
def run(rom, n, speed, keys='', old=False):
    put(rom, '/tmp/x.ch8'); c = f'-t {n} -s {speed} {"-o" if old else ""} {"-k " + keys if keys else ""} /tmp/x.ch8'; return subprocess.run(sh + ['/tmp/chip8 ' + c] if B else cmd(c), capture_output=True, text=True, timeout=200, stdin=subprocess.DEVNULL).stdout.split('\n')[:-1]
FONT = bytes.fromhex('f0909090f02060202070f010f080f0f010f010f09090f01010f080f010f0f080f090f0f010204040f090f090f0f090f010f0f090f09090e090e090e0f0808080f0e0909090e0f080f080f0f080f08080')
def python(rom, n, speed, keys='', old=False):      # written for this test from the description of the machine, not from the C program
    M = bytearray(4096); M[:80] = FONT; d = open(rom, 'rb').read()[:3584]; M[512:512 + len(d)] = d; V = [0] * 16; I = 0; pc = 512; S = []; G = set(); dt = st = 0; down = prev = -1; seed = 5; wait = None; bad = None
    K = [(int(k.split(':')[0]), k.split(':')[1]) for k in keys.split(',') if k]
    for pic in range(1, n + 1):
        while K and K[0][0] <= pic: c = K.pop(0)[1]; down = -1 if c == '.' else int(c, 16)
        for _ in range(speed):
            op = M[pc & 4095] << 8 | M[pc + 1 & 4095]; h = f'{op:04x}'; x, y, z = (int(c, 16) for c in h[1:]); nn = op & 255; nnn = op & 4095; pc += 2
            if h == '00e0': G.clear()
            elif h == '00ee':
                if not S: bad = 1; break
                pc = S.pop()
            elif h[0] == '1':
                stop = nnn == pc - 2; pc = nnn
                if stop: break
            elif h[0] == '2':
                if len(S) == 16: bad = 1; break
                S.append(pc); pc = nnn
            elif h[0] == '3': pc += 2 * (V[x] == nn)
            elif h[0] == '4': pc += 2 * (V[x] != nn)
            elif h[0] == '5': pc += 2 * (V[x] == V[y])
            elif h[0] == '6': V[x] = nn
            elif h[0] == '7': V[x] = (V[x] + nn) % 256
            elif h[0] == '8' and z in (0, 1, 2, 3, 4, 5, 6, 7, 14):
                a, b = V[x], V[y]; r, f = {0: (b, None), 1: (a | b, 0 if old else None), 2: (a & b, 0 if old else None), 3: (a ^ b, 0 if old else None), 4: (a + b, int(a + b > 255)), 5: (a - b, int(a >= b)), 6: (b >> 1, b & 1), 7: (b - a, int(b >= a)), 14: (b << 1, b >> 7)}[z]
                V[x] = r % 256
                if f is not None: V[15] = f
            elif h[0] == '9': pc += 2 * (V[x] != V[y])
            elif h[0] == 'a': I = nnn
            elif h[0] == 'b': pc = nnn + V[0]
            elif h[0] == 'c': seed = (seed * 1103515245 + 12345) % 2 ** 32; V[x] = ((seed >> 1) ^ (seed >> 16)) & nn
            elif h[0] == 'd':
                X, Y = V[x] % 64, V[y] % 32; f = 0
                for j in range(z):
                    for i in range(8):
                        if M[I + j & 4095] >> 7 - i & 1:
                            p = (X + i, Y + j)
                            if old and (p[0] > 63 or p[1] > 31): continue
                            p = (p[0] % 64, p[1] % 32); f |= p in G; G ^= {p}
                V[15] = int(f)
                if old: break
            elif h[0] == 'e' and nn in (0x9e, 0xa1): pc += 2 * ((down == V[x] % 16) == (nn == 0x9e))
            elif h[0] == 'f' and nn == 7: V[x] = dt
            elif h[0] == 'f' and nn == 0x15: dt = V[x]
            elif h[0] == 'f' and nn == 0x18: st = V[x]
            elif h[0] == 'f' and nn == 0x1e: I = (I + V[x]) % 65536
            elif h[0] == 'f' and nn == 0x29: I = V[x] % 16 * 5
            elif h[0] == 'f' and nn == 10:
                if wait is None: wait = -1
                if wait < 0 and down >= 0 and down != prev: wait = down
                if wait >= 0 and down != wait: V[x] = wait; wait = None
                else: pc -= 2; break
            elif h[0] == 'f' and nn == 0x33:
                for i, c in enumerate(f'{V[x]:03}'): M[I + i & 4095] = int(c)
            elif h[0] == 'f' and nn == 0x55:
                for i in range(x + 1): M[I & 4095] = V[i]; I += 1
            elif h[0] == 'f' and nn == 0x65:
                for i in range(x + 1): V[i] = M[I & 4095]; I += 1
            else: bad = 1; break
        prev = down; dt -= dt > 0
        if bad: break
    return [''.join('#' if (x, y) in G else '.' for x in range(64)) for y in range(32)], bad
T = C + '/chip8-test-suite/bin/'
def crc(s): import zlib; return f'{zlib.crc32(chr(10).join(s[:32]).encode()):08x}'
KNOWN = {'2-ibm-logo': '38ce2800', '3-corax+': '938b60da', '4-flags': '25bc318e', '5-quirks': '06140b09', '6-keypad': 'cb025eb2'}      # looked at once: a tick everywhere
if __name__ == '__main__':
    SHOW = '-show' in sys.argv      # prints the screens
    for name, n, keys in (('2-ibm-logo', 30, ''), ('3-corax+', 200, ''), ('4-flags', 300, ''), ('5-quirks', 1200, '60:1,66:.'), ('6-keypad', 200, '60:3,66:.,120:a,130:.')):
        got = run(T + name + '.ch8', n, 15 if name != '5-quirks' else 200, keys, True); p, b = python(T + name + '.ch8', n, 15 if name != '5-quirks' else 200, keys, True); ok(f'{name}: both the same', got[:32], p)
        if SHOW: print('\n'.join(l.replace('.', ' ').replace('#', '█') for l in got), crc(got))
        ok('      and every mark on it is a tick', crc(got), KNOWN[name])
    import json
    P = json.load(open(C + '/chip8Archive/programs.json')); R = random.Random(7); names = [k for k, v in P.items() if v.get('platform') == 'chip8']
    if B: names = ['br8kout', 'danm8ku', 'glitchGhost', 'mastermind']
    wrong = []; lit = 0
    for k in names:
        o = P[k].get('options', {}); rate = int(o.get('tickrate') or 20); n = max(60, min(900, 40000 // rate)); t = 20; keys = []
        while t < n: keys += [f'{t}:{R.choice("123456789abcdef0")}', f'{t + R.randint(2, 15)}:.']; t += R.randint(16, 40)
        for old in (False, True):
            got = run(f'{C}/chip8Archive/roms/{k}.ch8', n, rate, ','.join(keys), old); p, b = python(f'{C}/chip8Archive/roms/{k}.ch8', n, rate, ','.join(keys), old); lit += any('#' in l for l in p)
            if got[:32] != p or bool(got[32:]) != bool(b): wrong.append((k, old, b, got[32:]))
    ok(f'{len(names)} programs of the archive, each with both habits: the same picture ({lit} with something on it)', wrong, [])
    put(C + '/chip8Archive/roms/br8kout.ch8', '/tmp/x.ch8'); w = .8 if B else .3; p = Play(cmd('-s 7 /tmp/x.ch8'), [LEFT, '\r', '\x1b'], 80, 22, quiet=w, limit=30, end=8)
    ok('on the screen, and Esc', (any('▀' in l or '█' in l or '▄' in l for l in p.at[0]), 'Esc leaves' in p.at[0][19], p.raw.endswith(b'\x1b[?25h\x1b[?1049l'), p.code), (True, True, True, 0))
    open('/tmp/bad.ch8', 'wb').write(bytes.fromhex('00ee')); ok('a program that is none', run('/tmp/bad.ch8', 5, 5)[-1], 'it returns to nowhere, at 200'); open('/tmp/bad.ch8', 'wb').write(bytes.fromhex('2200')); ok('one that calls itself', run('/tmp/bad.ch8', 5, 50)[-1], 'it calls too deep, at 200')
    open('/tmp/bad.ch8', 'wb').write(b''); ok('an empty file', run('/tmp/bad.ch8', 5, 5)[-1], lambda s: 'empty' in s)
    done(*(['/tmp/chip8', '/tmp/*.ch8'] if B else []))
