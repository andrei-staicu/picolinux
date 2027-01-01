#!/usr/bin/env python3
"""The games tetris, 2048 and mines, each against a second version of its rules in Python: the same number at the start, the same keys, and
then every field, the points and the end have to be the same.  games.py RUN.sh ROOT (test/pc.sh), or games.py board"""
import os, re, shutil, subprocess, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from play import *
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = sys.argv[1] == 'board'; slow = .6 if B else .15
for g in ('tetris', '2048', 'mines'):
    if B: subprocess.run([x for x in BOARD if x != '-tt'] + [f'cat > /tmp/{g}'], stdin=open(f'{D}/packages/{g}/{g}.lyne'), check=True); subprocess.run([x for x in BOARD if x != '-tt'] + [f'chmod 755 /tmp/{g}'], check=True)
    else: shutil.copy(f'{D}/packages/{g}/{g}.lyne', f'{sys.argv[2]}/tmp/{g}'); os.chmod(f'{sys.argv[2]}/tmp/{g}', 0o755)
def play(cmd, keys, W=80, H=24, **k): return Play(BOARD + ['/tmp/' + cmd] if B else [sys.argv[1], '-c', 'picolyne /tmp/' + cmd], keys, W, H, slow, first=30, limit=400, **k)
class Random:       # rand() of the library
    def __init__(r, n): r.s = 2 if n == 1 else n
    def __call__(r, a, b): r.s = (r.s * 1103515245 + 12345) & 0xffffffff; return a + (((r.s >> 1) ^ (r.s >> 16)) & 0x7fffffff) % (b - a + 1)

# ---- tetris: looks for the place with the fewest holes, as people do, and so fills rows ----
SH = [['....', '####', '....', '....'], ['##', '##'], ['.#.', '###', '...'], ['.##', '##.', '...'], ['##.', '.##', '...'], ['#..', '###', '...'], ['..#', '###', '...']]
def turned(s): return [''.join(s[len(s) - 1 - x][y] for x in range(len(s))) for y in range(len(s))]
def tetris(number, pieces):
    r = Random(number); F = [[0] * 10 for _ in range(20)]; keys = []; score = rows = 0; coming = r(0, 6); over = False
    def free(s, x, y): return all(0 <= x + i < 10 and y + j < 20 and (y + j < 0 or not F[y + j][x + i]) for j, l in enumerate(s) for i, c in enumerate(l) if c == '#')
    def deal():
        nonlocal coming
        p = coming; coming = r(0, 6); return SH[p], (10 - len(SH[p])) // 2, -1 if p == 0 else 0
    s, x0, y0 = deal()
    for _ in range(pieces):
        best = None; t = s
        for turn in range(4):
            if turn:
                t = turned(t)
            if not free(t, x0, y0): break
            for way in (-1, 1):
                x = x0
                while free(t, x, y0):
                    y = y0
                    while free(t, x, y + 1): y += 1
                    G = [l[:] for l in F]; out = 0
                    for j, l in enumerate(t):
                        for i, c in enumerate(l):
                            if c == '#':
                                if y + j < 0: out = 1
                                else: G[y + j][x + i] = 1
                    full = sum(map(all, G)); G = [[0] * 10] * full + [l for l in G if not all(l)]; h = [next((20 - j for j in range(20) if G[j][i]), 0) for i in range(10)]
                    holes = sum(h[i] - sum(G[j][i] for j in range(20)) for i in range(10)); cost = 8 * holes + sum(h) + 2 * sum(abs(h[i] - h[i + 1]) for i in range(9)) - 9 * full + 99 * out
                    if best is None or cost < best[0]: best = (cost, turn, x, y, G, full)
                    x += way
        cost, turn, x, y, F, full = best; keys.append(UP * turn + (RIGHT if x > x0 else LEFT) * abs(x - x0) + ' '); score += 2 * (y - y0) + [0, 40, 100, 300, 1200][full] * (rows // 10 + 1); rows += full
        s, x0, y0 = deal()
        if not free(s, x0, y0): over = True; break
    return keys, F, score, rows, over
def field(p): return [[int(p.term.buffer[j + 1][1 + 2 * i].bg != 'default') for i in range(10)] for j in range(20)]
for number, n in (((7, 25),) if B else ((7, 60), (12, 45), (99, 45))):
    keys, F, score, rows, over = tetris(number, n); p = play(f'tetris {number} still', keys + ['x'], end=.3); got = field(p)
    same = sum(got[j][i] != F[j][i] for j in range(20) for i in range(10) if not (j < 3 and 3 <= i < 7))       # the new piece stands there
    ok(f'tetris {number}: {n} pieces, {rows} rows, {score} points', (p.screen[2][25:].strip(), p.screen[5][25:].strip(), same), (str(score), str(rows), 0)); ok('      rows were full', rows, lambda r: r >= (2 if B else 10))
p = play('tetris 3 still', [' '] * 14 + ['\r', 'q']); ok('tetris: the end, and again', ('Enter: again' in '\n'.join(p.at[13]), 'Enter: again' in '\n'.join(p.at[14]), p.at[14][2][25:], p.code), (True, False, '0', 0))
p = play('tetris 3 still', [LEFT * 9, RIGHT * 20, UP * 7, 'q']); ok('tetris: the walls hold', p.code, 0)
p = play('tetris 5', [2.5 if not B else 4, 'x', 'q']); ok('tetris: it falls by itself', len(p.raw) - len(play('tetris 5 still', [2.5 if not B else 4, 'x', 'q']).raw), lambda n: n > 100)
p = play('tetris 5 still', [(30, 10), (80, 24), 'q']); ok('tetris: a window that is too small, and a larger one', ('needs a window' in p.at[0][0], p.at[1][1][21:33].split()), (True, ['│', 'points']))

# ---- 2048 ----
def g2048(number, want):
    r = Random(number); g = [0] * 16; score = 0; keys = []
    def put():
        free = [i for i in range(16) if not g[i]]
        if free: i = free[r(0, len(free) - 1)]; g[i] = 4 if r(1, 10) == 1 else 2
    def lines(k): return [[(i * 4 + j, i * 4 + 3 - j, j * 4 + i, 12 - j * 4 + i)[k] for j in range(4)] for i in range(4)]
    def push(k):
        nonlocal score
        was = g[:]
        for l in lines(k):
            v = [was[i] for i in l if was[i]]; o = []
            while v: a = v.pop(0); (v and v[0] == a) and (v.pop(0), ); o.append(a)
            o = []; v = [was[i] for i in l if was[i]]
            while v:
                a = v.pop(0)
                if v and v[0] == a: a *= 2; v.pop(0); score += a
                o.append(a)
            for i, a in zip(l, o + [0] * 4): g[i] = a
        return g != was
    put(); put(); n = 0
    while n < want:
        n += 1; done = False
        for k in (0, 3, 0, 1, 2) if n % 9 else (3, 0, 1, 2):
            keys.append((LEFT, RIGHT, UP, DOWN)[k])
            if push(k): put(); done = True; break
        if not done: break
    return keys, g, score, not done
for number, n in (((4, 40),) if B else ((4, 2000), (2, 2000), (3, 80))):
    keys, g, score, over = g2048(number, n); blocks = [''.join(keys[i:i + 20]) for i in range(0, len(keys), 20)]; p = play(f'2048 {number}', blocks, end=.3)
    got = [int('0' + p.screen[3 + i // 4 * 3][1 + i % 4 * 8:][:7].replace('.', ' ').strip()) for i in range(16)]; ok(f'2048 {number}: {len(keys)} keys, {score} points, the largest is {max(g)}', (got, p.screen[0].split()[0], 'no move is left' in p.screen[15]), (g, str(score), over))

# ---- mines ----
def mines(number, W, H, N, safe):
    r = Random(number); m = set(); near = {}
    def around(i): return [j * W + k for j in range(i // W - 1, i // W + 2) for k in range(i % W - 1, i % W + 2) if (j, k) != (i // W, i % W) and 0 <= j < H and 0 <= k < W]
    while len(m) < N:
        i = r(0, W * H - 1)
        if i not in m and i != safe and i not in around(safe): m.add(i)
    for i in range(W * H): near[i] = sum(j in m for j in around(i))
    def opened(i, seen):
        todo = [i]
        while todo:
            i = todo.pop()
            if i in seen: continue
            seen.add(i); near[i] or todo.extend(around(i))
    return m, near, opened
def go(a, b, W): return (DOWN if b // W > a // W else UP) * abs(b // W - a // W) + (RIGHT if b % W > a % W else LEFT) * abs(b % W - a % W)
for level, W, H, N, number in (('easy', 9, 9, 10, 4),) if B else (('easy', 9, 9, 10, 4), ('middle', 16, 14, 34, 8), ('hard', 30, 16, 90, 2)):
    at = H // 2 * W + W // 2; m, near, opened = mines(number, W, H, N, at); seen = set(); opened(at, seen); keys = [' ']; first = None
    def shown(s): return {i: s[1 + i // W][2 + i % W * 2] for i in range(W * H)}
    flag = min(m); keys.append(go(at, flag, W) + 'f'); at = flag; before = set(seen)
    for i in range(W * H):
        if i not in m and i not in seen: keys.append(go(at, i, W) + ' '); at = i; opened(i, seen)
    p = play(f'mines {level} {number}', keys, end=.3); s = shown(p.at[0]); ok(f'mines {level}: the first step', all((s[i] == (str(near[i]) if near[i] else ' ')) == (i in before) and (i in before or s[i] == '.') for i in s), True)
    ok('      a flag', (shown(p.at[1])[flag], p.at[1][H + 2].split()[0]), ('!', str(N - 1))); s = shown(p.screen); ok('      all numbers, and the end', ([i for i in s if i not in m and s[i] != (str(near[i]) if near[i] else ' ')], 'all clear' in p.screen[H + 2]), ([], True))
    x = H // 2 * W + W // 2; p = play(f'mines {level} {number}', [' ', go(x, flag, W) + ' ', 'n', 'q']); s = shown(p.at[1]); ok('      a mine: all of them are seen, and again', ({i for i in s if s[i] == '*'} == m, 'that was a mine' in p.at[1][H + 2], set(shown(p.at[2]).values()), p.code), (True, True, {'.'}, 0))
if not B:       # a number whose flags are all there opens the rest
    at = 40; m, near, opened = mines(4, 9, 9, 10, at); seen = set(); opened(at, seen); ar = lambda i: [j * 9 + k for j in range(i // 9 - 1, i // 9 + 2) for k in range(i % 9 - 1, i % 9 + 2) if (j, k) != (i // 9, i % 9) and 0 <= j < 9 and 0 <= k < 9]
    i = next(i for i in sorted(seen) if near[i] and any(j not in m and j not in seen for j in ar(i))); keys = [' ']; x = at
    for j in ar(i):
        if j in m: keys.append(go(x, j, 9) + 'f'); x = j
    keys += [go(x, i, 9) + ' ', 'q']; [opened(j, seen) for j in ar(i) if j not in m]; p = play('mines easy 4', keys); s = p.at[-2]; ok('mines: a number with all its flags opens the rest', [j for j in seen if s[1 + j // 9][2 + j % 9 * 2] == '.'], [])
done(*(['/tmp/tetris', '/tmp/2048', '/tmp/mines'] if B else []))
