#!/usr/bin/env python3
"""The PicoLyne libraries stats and settings, on the board of test/dev/dev boot, against Python's own statistics.  test/libs.py"""
import random, statistics as S; from onboard import *; random.seed(4); install('stats', 'settings')
def lyne(text, *a): on('cat > /tmp/libs.lyne', text); return on('picolyne /tmp/libs.lyne ' + ' '.join(a))
def get(p): return on(f'cat "{p}"')
L = [[random.uniform(-50, 50) for _ in range(n)] for n in (1, 2, 3, 8, 9, 40, 101)] + [[5.0] * 7]; src = 'import stats\n'
for l in L: src += f'l = {l}\nprint(stats.mean(l), stats.median(l), stats.spread(l), stats.slope(l), stats.middle(l))\nprint(stats.smooth(l, {min(3, len(l))}))\n'
o = lyne(src).split('\n'); wrong = []
def near(a, b): return abs(a - b) < 2e-4 * max(1, abs(b))
for i, l in enumerate(L):
    n = len(l); s = sorted(l); k = min(3, n); want = [S.mean(l), S.median(l), S.stdev(l) if n > 1 else 0, S.linear_regression(range(n), l).slope if n > 1 else 0, S.mean(s[n // 4:n - n // 4])]; w2 = [S.mean(l[j:j + k]) for j in range(n - k + 1)]
    try: g = [float(x) for x in o[2 * i].split()]; g2 = [float(x) for x in o[2 * i + 1].strip('[]').split(',')]; r = len(g) == 5 and len(g2) == len(w2) and all(map(near, g + g2, want + w2))
    except ValueError: r = False
    if not r: wrong.append((o[2 * i:2 * i + 2], want, w2))
ok('stats against Python', wrong[:1], []); ok('int lists, an empty one, too many neighbours', lyne('import stats\nprint(stats.mean([1, 2, 4, 5]))\ntry: print(stats.mean([0.0][:0]))\nexcept e: print(e)\ntry: print(stats.smooth([1, 2], 3))\nexcept e: print(e)\n'), '3.0\nstats: an empty list\nstats: 3 neighbours in a list of 2\n')
P = "/root/it's mine.conf"; on(f'cat > "{P}"', '# the oven\nlimit = 180\n\n# limit = 9\n name=Ana = Maria \nodd line\n')
ok('reading', lyne(f'import settings\ns = settings.load("{P}")\nprint(s["limit"], s["name"], len(s), s.get("none", "-"))\nprint(len(settings.load("/root/none.conf")))\n'), '180 Ana = Maria 2 -\n0\n')
lyne(f'import settings\nsettings.put("{P}", "limit", "175")\nsettings.put("{P}", "new", "a b")\nsettings.put("{P}", "empty", "")\n'); ok('writing leaves the rest', get(P), '# the oven\nlimit = 175\n\n# limit = 9\n name=Ana = Maria \nodd line\nnew = a b\nempty = \n')
ok('a file that is not there', (lyne('import settings\nsettings.put("/root/fresh.conf", "a", "1")\n'), get('/root/fresh.conf')), ('', 'a = 1\n'))
ok('what cannot be kept', lyne(f'import settings\nfor a, b in [("a=b", "1"), ("", "1"), ("x", "1\\n2"), ("x", " 1")]:\n    try: settings.put("{P}", a, b)\n    except e: print(e)\n'), 'settings: a=b cannot be a name\nsettings:  cannot be a name\n' + 'settings: a value is one line, without spaces at its ends\n' * 2)
on(f'rm -f "{P}" /root/fresh.conf; pkg remove stats settings'); done()
