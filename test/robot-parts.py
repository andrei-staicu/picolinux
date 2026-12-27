#!/usr/bin/env python3
"""The arithmetic of packages/robot-parts, compiled for the PC (test/pc.sh), against python3 with 64 bits.  robot-parts.py ROOT RUN.sh [SEED]"""
import math, os, random, re, subprocess, sys
root, run, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 1; R = random.Random(seed)
here = os.path.dirname(os.path.abspath(__file__)) + '/../packages/robot-parts/'; lib = root + '/data/local/share/lyne/'; os.makedirs(lib, exist_ok=True)
for f in os.listdir(here):
    if f.endswith('.lyne'): open(lib + f, 'w').write(open(here + f).read())
bad = 0
def go(text):
    open(root + '/root/robot.lyne', 'w').write(text); r = subprocess.run([run, '-c', 'cd /root; picolyne robot.lyne'], capture_output=True, text=True, timeout=120)
    if r.stderr: print(r.stderr[:2000])
    return [[float(x) for x in l.split()] for l in r.stdout.splitlines()]
def ok(what, got, want, by):
    global bad; d = max([abs(a - b) for g, w in zip(got, want) for a, b in zip(g, w)], default=9); good = len(got) == len(want) and len(got) > 0 and d <= by; bad |= not good; print(f'{"ok  " if good else "FAIL"} {what}: {len(got)} of {len(want)} lines, the largest difference is {d:.2g}')
# a walk of 400 steps, on exact arcs
steps = [(R.randint(-60, 90), R.randint(-60, 90)) for _ in range(400)]; x = y = h = 0.0; l = r = 0; want = []; T, M = .16, .000155
for a, b in steps:
    l += a; r += b; p, q = a * M, b * M; w = (q - p) / T
    if a == b: x += p * math.cos(h); y += p * math.sin(h)
    else: rad = (p + q) / 2 / w; x += rad * (math.sin(h + w) - math.sin(h)); y -= rad * (math.cos(h + w) - math.cos(h))
    h = math.remainder(h + w, 2 * math.pi); want.append((x, y, h))
got = go(f'import diffdrive\nb = diffdrive.Base({T}, {M})\nl = 7\nr = -9\ndiffdrive.odometry(b, l, r)\nfor s in {[a * 1000 + b for a, b in steps]}:\n    r += (s + 500) % 1000 - 500\n    l += (s - ((s + 500) % 1000 - 500)) // 1000\n    diffdrive.odometry(b, l, r)\n    print "{{b.x:.6f}} {{b.y:.6f}} {{b.heading:.6f}}"\n')
ok('odometry', got, want, 2e-4)
pairs = [(round(R.uniform(-1, 1), 3), round(R.uniform(-5, 5), 3)) for _ in range(20)]
got = go(f'import diffdrive\nb = diffdrive.Base({T}, {M})\n' + ''.join(f'l_, r_ = diffdrive.wheels(b, {v}, {w})\nv_, w_ = diffdrive.both(b, l_, r_)\nprint "{{l_:.5f}} {{r_:.5f}} {{v_:.5f}} {{w_:.5f}}"\n' for v, w in pairs)); ok('wheels and back', got, [(v - w * T / 2, v + w * T / 2, v, w) for v, w in pairs], 2e-5)
# a controller with a motor behind it, whose output is at the limit for a while
def step(c, want, now):
    kp, ki, kd, dt = c['k']; e = want - now; part = ki * e * dt; out = kp * e + c['s'] + part - (kd * (now - c['l']) / dt if c['l'] is not None else 0); c['l'] = now
    if not (out >= 100 and part >= 0 or out <= -100 and part <= 0): c['s'] = max(-100, min(100, c['s'] + part))
    return max(-100, min(100, out))
for k in ((.5, 4, 0, .02), (3, 9, .05, .02), (.2, 0, 0, .02), (1, 30, .01, .01)):
    c = {'k': k, 's': 0, 'l': None}; s = 0; want = []
    for i in range(300): goal = 90 if i < 100 else -150 if i < 200 else 20; u = step(c, goal, s); s += (u - s) * .1; want.append((u, s))
    got = go(f'import pid\nc = pid.Pid({k[0]}, {k[1]}, {k[2]}, dt={k[3]})\ns = 0.0\nfor i in range(300):\n    goal = 90 if i < 100 else -150 if i < 200 else 20\n    u = pid.step(c, goal, s)\n    s += (u - s) * 0.1\n    print "{{u:.4f}} {{s:.4f}}"\n'); ok(f'pid {k}', got, want, .02)
# the pulses: 1000 ticks in a period
sp = [100, 99.5, 50, 1, .5, -33.3, -100]; got = go('import motor\n' + ''.join(f'print motor.word({s}, 40) & 0xfff, motor.word({s}, 40) >> 12 & 1023, motor.word({s}, 40) >> 22 & 1023\n' for s in sp)); ok('pulses: how long at 1, how long a period', [(g[0], g[1] + 2, g[1] + 2 + g[2] + 6) for g in got], [(39, min(int(abs(s) * 10 + 1e-6), 1000), 1000) for s in sp], 6)
# the table of the encoder: the state is B A, forward is 0 1 3 2
t = [int(v, 0) for v in re.search(r'code = \[(.*?)\]', open(here + 'encoder.lyne').read())[1].split(',')][:16]; ring = [0, 1, 3, 2]; t[15] = 15; way = lambda a, b: (ring.index(b) - ring.index(a)) % 4
good = all({14: 1, 0x8f: 1, 21: 3, 15: 0}[t[a * 4 + b]] == way(a, b) % 4 * (way(a, b) != 2) for a in range(4) for b in range(4)); print('ok   encoder: the table' if good else 'FAIL encoder: the table'); bad |= not good
want = [(121,), (102,), (205,), (410,)]; got = go('import pca9685\nprint pca9685.divider(50)\nprint pca9685.ticks(500)\nprint pca9685.ticks(1000)\nprint pca9685.ticks(2000)\n'); ok('pca9685: 50 Hz, 0.5, 1 and 2 ms', got, want, 0)
sys.exit(bad)
