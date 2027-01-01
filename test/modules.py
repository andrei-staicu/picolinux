#!/usr/bin/env python3
"""The PicoLyne modules menu and table from the store, on the board of test/dev/dev boot: installed, imported, used, missing, removed."""
import csv, io, random, re; from onboard import *
install('menu', 'table'); put = lambda n, t: on(f'mkdir -p /tmp/m; cat > /tmp/m/{n}.lyne', t); run = lambda n: on(f'cd /tmp/m; picolyne {n}.lyne')
put('a', 'import table\ntable.show([["name", "km"], ["Ană", "12"], ["Bogdan", "-7.5"], ["x", "1", "more"]])\n'); ok('a table', run('a'), 'name    km\n----------\nAnă       12\nBogdan  -7.5\nx          1  more\n')
R = random.Random(2); rows = [[''.join(R.choice('ab ,"\n\'ș1') for _ in range(R.randint(0, 6))) for _ in range(3)] for _ in range(12)]; b = io.StringIO(); csv.writer(b, lineterminator='\r\n').writerows(rows); on('cat > /tmp/m/x.csv', b.getvalue())
put('b', 'import table\nr = table.parse(read("/tmp/m/x.csv"))\nprint r\nprint table.parse(table.csv(r)) == r\n'); o = run('b'); import json; ok('CSV as Python writes it', json.loads(o[:o.rindex(']]') + 2].replace('\n', '\\n')), rows); ok('and back', o.rstrip().endswith('true'))
for t, w in (('', '[]'), ('a', '[["a"]]'), ('"a', '[["a"]]'), ('a,', '[["a", ""]]'), ('\n\n', '[]'), ('""\n', '[[""]]')): on('cat > /tmp/m/x.csv', t); ok(f'CSV: {t!r}', run('b').split('\n')[0], w)
put('c', 'import menu\nl = ["tea", "coffee", "water", "wine"]\ni = menu.choose("What?", l)\nprint "chosen", i\nif i == 1: print "sure", menu.yes("Sure?")\nif i == 2: print "name", menu.ask("Your name")\n')
def go(keys, H=12): p = Play(BOARD + ['cd /tmp/m; picolyne c.lyne'], keys, 40, H, quiet=.8, first=15, end=6); return p, re.sub(r'\x1b\[\?1049h.*?\x1b\[\?1049l|\x1b\[[0-9;?]*[a-zA-Z]', '', p.raw.decode(), flags=re.S).replace('\r', '').split()
p, e = go([DOWN, 'w', 'w', 'w', UP, 'q']); ok('the list', p.at[0][:6], [' What?', '', '  tea', '  coffee', '  water', '  wine']); ok('q', e, ['chosen', '-1'])
ok('down, Enter, yes', go([DOWN, '\r', DOWN, '\r'])[1], ['chosen', '1', 'sure', 'true']); ok('up goes around, a question', go([UP, UP, '\r', 'Ana ș\r'])[1], lambda e: e[:2] == ['chosen', '2'] and e[-2:] == ['Ana', 'ș'] and 'Your' in e); ok('the letter w, twice', go(['w', 'w', '\r'])[1], ['chosen', '3'])
put('c', 'import menu\nl = [str(i) for i in range(300)]\nprint "chosen", menu.choose("Many", l)\nprint "chosen", menu.choose("None", l[:0])\n'); p, e = go(['\x1b[6~', '\x1b[6~', '\x1b[F', '\x1b[H', UP, UP, '\r', 'x'], 10); ok('a list that is longer than the screen', (p.at[0][9].strip(), p.at[2][9].strip(), e), ('7 of 300', '300 of 300', ['chosen', '298', 'chosen', '-1']))
on('pkg remove menu table'); ok('removed: the program says what is missing', [w in run('c') for w in ('there is no menu.lyne', 'pkg install menu')], [True, True]); on('rm -r /tmp/m'); done()
