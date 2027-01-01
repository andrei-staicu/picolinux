#!/usr/bin/env python3
"""The package adventure: all instructions of the Z-machine, version 3; the story from the beginning to its end; saving in between; damaged
stories; and, when dfrotz is installed (apt install frotz), long random walks that have to give the same text there.
adventure.py RUN.sh ROOT, or adventure.py board. test/adventure/codes.z3 is made of codes.inf: inform -v3"""
import os, random, re, shutil, subprocess, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from play import *
T = os.path.dirname(os.path.abspath(__file__)); D = os.path.dirname(T); B = sys.argv[1] == 'board'; S = D + '/packages/adventure/story.z3'; sh = [x for x in BOARD if x != '-tt']
subprocess.run([sys.executable, D + '/kit/picobuild', D + '/packages/adventure/adventure.c', '-o', '/tmp/adventure.flat'], check=True, stdout=subprocess.DEVNULL)
def put(d, to):
    d = open(d, 'rb').read() if isinstance(d, str) else d
    if B: subprocess.run(sh + [f'cat > {to}; chmod 755 {to}'], input=d, check=True)
    else: open(sys.argv[2] + to, 'wb').write(d); os.chmod(sys.argv[2] + to, 0o755)
put('/tmp/adventure.flat', '/tmp/adventure'); put(S, '/tmp/story.z3'); put(T + '/adventure/codes.z3', '/tmp/codes.z3')
E = 'HOME=/tmp/advhome; export HOME; mkdir -p $HOME; '; cmd = lambda a: BOARD + [E + '/tmp/adventure ' + a] if B else [sys.argv[1], '-c', E + '/lib/flat /tmp/adventure ' + a]
def run(a, lines=(), t=60):
    r = subprocess.run((sh + [E + '/tmp/adventure ' + a]) if B else cmd(a), input=('\n'.join(lines) + '\n' if lines else '').encode(), capture_output=True, timeout=t); return r.stdout.decode('utf-8', 'replace').replace('\r', ''), r.returncode
words = lambda s: [l for l in (' '.join(l.replace('>', ' ').split()) for l in s.split('\n')) if l]
flat = lambda s: ' '.join(s.replace('>', ' ').split())
walk = open(T + '/adventure/walk.txt').read().split('\n')[:-1]
ok('all instructions', words(run('/tmp/codes.z3')[0]), open(T + '/adventure/codes.out').read().split('\n')[:-1])
s, r = run('/tmp/story.z3', walk); ok('the story, to its end', ('something begins to hum' in s, 'scored 5 out of a possible 5' in flat(s), r), (True, True, 0)); ok('      the same with little memory', run('-m 1 /tmp/story.z3', walk)[0], s)
k = len(walk) // 2; run('/tmp/story.z3', walk[:k] + ['save', 'half']); t, _ = run('/tmp/story.z3', ['take hook', 'restore', 'half'] + walk[k:]); ok('saved in the middle, another time from there', ('something begins to hum' in t, 'scored 5 out of a possible 5' in flat(t)), (True, True))

def spoil(c): subprocess.run((sh + [f'cd /tmp/advhome/.adventure; {c}']) if B else ['sh', '-c', f'cd {sys.argv[2]}/tmp/advhome/.adventure; {c}'], check=True)
spoil('head -c 300 half > short; (head -c 30 half; echo xxxxxxxx; tail -c 50 half) > mixed; echo none > other')
for n, w in (('short', 'the file is damaged'), ('other', 'this is no place in this story'), ('absent', '')): t, r = run('/tmp/story.z3', ['restore', n, 'look']); ok(f'restore: {n}', (w in t, t.count('Waves slap') == 2, r), (True, True, 0))
t, r = run('/tmp/story.z3', ['save', '../../../etc/x y', 'look']); ok('a name that leads elsewhere', subprocess.run((sh + ['ls -A /tmp/advhome/.adventure']) if B else ['ls', '-A', sys.argv[2] + '/tmp/advhome/.adventure'], capture_output=True, text=True).stdout.count('.._.._.._etc_x_y'), 1)
ok('no story', [run(a)[1] for a in ('/tmp/none.z3', '/tmp/adventure', '-x')], [1, 1, 1])
verbs = 'look,inventory,n,s,u,d,e,w,take all,drop all,x me,x boat,x fog,take hook,x gutter,search gutter,take something,take key,unlock door with key,open door,close door,lock door with key,read letter,take letter,search coat,turn on torch,turn off torch,x switch,pull lever,take fuse,take new fuse,take black fuse,put new fuse in socket,put torch in socket,x socket,x lamp,wait,jump,score,xyzzy,take the the,put,put all in socket,open,enter door,eat letter,wear coat,take hook and letter,drop torch. take it,again,g,verify,n. n. u,take all but hook'.split(',')
df = shutil.which('dfrotz') or ('/usr/games/dfrotz' if os.path.exists('/usr/games/dfrotz') else None)
if df:
    R = random.Random(11); wrong = []; n = 0
    for f in [S] + [x for x in sys.argv[3:] if x.endswith('.z3')]:
        put(f, '/tmp/other.z3')
        for i in range(3 if B else 40):
            c = []
            while len(c) < 120: c += walk[:R.randrange(len(walk))] if R.random() < .05 else [R.choice(verbs)]
            a = flat(run('/tmp/other.z3', c)[0]); b = flat(subprocess.run([df, '-m', '-p', '-w', '200', f], input='\n'.join(c) + '\n', capture_output=True, text=True).stdout.split('.z3.', 1)[1]); n += len(c); z = min(len(a), len(b))
            if a[:z] != b[:z] or z < 3000: j = next((j for j in range(z) if a[j] != b[j]), z); wrong.append((i, a[max(0, j - 80):j + 80], b[max(0, j - 80):j + 80]))
    ok(f'{n} random commands: the same text as dfrotz', wrong[:2], [])
else: print('      dfrotz is not installed: no comparison with it')
if not B:       # a story with wrong bytes may say so or be nonsense, but it may not crash
    R = random.Random(3); d = open(S, 'rb').read(); c = open(T + '/adventure/codes.z3', 'rb').read(); dead = []
    for i in range(300):
        x = bytearray(c if i % 3 else d)
        for _ in range(R.choice((1, 3, 20, 200))): x[R.randrange(8 if i % 5 else 26, len(x))] = R.randrange(256)
        put(bytes(x), '/tmp/bad.z3')
        try:
            p = subprocess.run(['timeout', '-s', 'KILL', '4'] + cmd(f'-m {R.choice((1, 72))} /tmp/bad.z3 | head -c 100000'), input='\n'.join(walk).encode(), capture_output=True)
            if b'egmentation' in p.stdout + p.stderr or b'signal' in p.stderr or b'Illegal' in p.stderr: dead.append((i, p.stderr[-200:]))
        except subprocess.TimeoutExpired: pass
    ok('300 damaged stories, none crashes', dead[:3], [])
w = .8 if B else .3; p = Play(cmd('/tmp/story.z3'), ['take hook\r', 'n\r', 'save\r', 'x\r', 'quit\r', 'y\r'], 60, 16, quiet=w, limit=60); s = p.at
ok('the line at the top', (s[0][0].split(), s[1][0].split()), ('Landing 0 points, 0 moves'.split(), 'In front of the lighthouse 0 points, 1 moves'.split())); ok('the end', (p.code, b'\x1b[r' in p.raw), (0, True))
p = Play(cmd('/tmp/story.z3'), [' ', ' ', 'look\r', 'look\r', ' ', ' ', '\x03'], 40, 10, quiet=w); ok('a small window waits', any('more' in l for l in Play(cmd('/tmp/story.z3'), ['', '\x03'], 40, 10, quiet=w).at[0]))
done(*(['/tmp/adventure', '/tmp/*.z3', '/tmp/advhome'] if B else []))
