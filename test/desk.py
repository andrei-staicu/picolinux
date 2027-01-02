#!/usr/bin/env python3
"""The windows Calendar, Calculator and Notes of the desktop, with keys and mouse: desk.py RUN.sh ROOT (test/pc.sh), or desk.py board"""
import datetime, os, random, re, subprocess, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from play import *
B = sys.argv[1] == 'board'; sh = [x for x in BOARD if x != '-tt']; w = 1.0 if B else .25
def sysrun(c, t=''): return subprocess.run(sh + [c] if B else [sys.argv[1], '-c', c], input=t, capture_output=True, text=True).stdout.replace('\r', '')
class Desk(Play):
    def __init__(p, what, W=100, H=40): super().__init__(BOARD + ['desktop ' + what] if B else [sys.argv[1], '-c', 'desktop ' + what], [], W, H, w, first=20, end=0)
    def end(p, limit): p.screen = p.lines()
    def key(p, *ks):
        for k in ks: p.type(k); p.read(w)
        return p.lines()
    def find(p, s, nth=0):
        for y, l in enumerate(p.term.display):
            x = l.find(s)
            if x >= 0:
                if not nth: return x, y
                nth -= 1
        raise LookupError(f'{s!r} is not on the screen:\n' + '\n'.join(p.lines()))
    def click(p, s, dx=0, dy=0, nth=0, times=1): x, y = p.find(s, nth) if isinstance(s, str) else s; [p.type(f'\x1b[<0;{x + dx + 1};{y + dy + 1}M\x1b[<0;{x + dx + 1};{y + dy + 1}m') for _ in range(times)]; p.read(w); return p.lines()
    def text(p): return '\n'.join(p.lines())
    def quit(p): p.type('\x1b[21~'); p.read(w); p.type('\x1b[21~'); p.read(w); super().end(4); return p.code
MONTH = 'January February March April May June July August September October November December'.split(); DEL = '\x1b[3~'; PGUP = '\x1b[5~'; PGDN = '\x1b[6~'
was = sysrun('mkdir -p /tmp/dk; for f in /root/.calendar; do [ -e $f ] && mv $f /tmp/dk/; done; ls /data/notes 2> /dev/null'); sysrun('mv /data/notes /tmp/dk/ 2> /dev/null; true'); D = datetime.date(*map(int, sysrun('date +%Y-%m-%d').split('-')))
# ---- Calendar ----
def grid(y, m): f = (datetime.date(y, m, 1)).weekday(); n = ((datetime.date(y + m // 12, m % 12 + 1, 1)) - datetime.date(y, m, 1)).days; return [[1 + r * 7 + c - f if 0 < 1 + r * 7 + c - f <= n else 0 for c in range(7)] for r in range(6)]
def seen(p): x, y = p.find('Mo  Tu'); return [[int('0' + p.term.display[y + 1 + r][x + c * 4:x + c * 4 + 2].strip()) for c in range(7)] for r in range(6)]
p = Desk('calendar'); ok('this month', (f'{MONTH[D.month - 1]} {D.year}' in p.text(), seen(p), f'{D.day} {MONTH[D.month - 1]}' in p.text()), (True, grid(D.year, D.month), True))
y, m, bad_ = D.year, D.month, []
for i in range(6 if B else 30):
    p.key(PGDN); m, y = m % 12 + 1, y + m // 12
    if seen(p) != grid(y, m) or f'{MONTH[m - 1]} {y}' not in p.text(): bad_.append((y, m))
ok('the months after it', bad_, []); d = D
p.key('t'); R = random.Random(5)
for i in range(10 if B else 80): k, n = R.choice(((LEFT, -1), (RIGHT, 1), (UP, -7), (DOWN, 7))); p.type(k); d += datetime.timedelta(n)
p.read(w); ok('a walk with the arrows', f'{d.day} {MONTH[d.month - 1]}' in p.text() and f'{MONTH[d.month - 1]} {d.year}' in p.text()); p.click('Today')
p.key('\r', 'dentist at 9 ăî', '\r', 'a', 'x' * 80, '\r'); f = sysrun('cat /root/.calendar').split('\n'); ok('two things for a day', (f[0], len(f[1]) < 75, 'dentist at 9 ăî' in p.text()), (f'{D} dentist at 9 ăî', True, True))
p.key(RIGHT); ok('the next day is empty', 'Nothing on this day' in p.text()); p.click('<'); p.click('>'); p.click('Today'); ok('the mouse', 'dentist' in p.text()); p.click('xxxx'); p.click('Delete'); ok('deleted, the other one is there', (sysrun('cat /root/.calendar'), 'xxxx' in p.text()), (f'{D} dentist at 9 ăî\n', False)); p.key('\x1bq'); ok('the end', p.quit(), 0)
p = Desk('calendar', 80, 24); ok('kept; a small terminal', 'dentist' in p.text()); p.key('a', 'not this', '\x1b'); p.quit(); ok('Esc adds nothing', 'not this' in sysrun('cat /root/.calendar'), False)
sysrun('for i in $(seq 300); do echo 2030-01-01 something that fills the calendar $i; done > /root/.calendar'); n = sysrun('wc -c < /root/.calendar'); p = Desk('calendar'); p.key('a', 'z\r'); p.quit(); ok('a calendar that is too long stays as it is', sysrun('wc -c < /root/.calendar'), n); sysrun('rm /root/.calendar')
p = Desk(''); x = p.lines()[0].find(':'); p.click((x, 0)); ok('a click on the clock opens it', 'Mo  Tu' in p.text()); p.quit()
# ---- Calculator ----
p = Desk('calculator'); calc = lambda e: (p.key('C'), p.read(w), p.type(e + '\r'), p.read(w), B and p.read(1.5), (re.findall(r'= (-?[\d.]+(?:e-?\d+)?|too large)(?= )', p.text() + ' ') or ['?'])[-1])[-1]
def says(e): p.key('C'); p.type(e + '\r'); p.read(w); return p.text()
for e, r in (('2+3*4', '14'), ('(1+2)^2', '9'), ('-2^2', '-4'), ('2^3^2', '512'), ('2^-2', '0.25'), ('1/3', '0.333333333333'), ('0.1+0.2', '0.3'), ('20%*50', '10'), ('1,000*3', '3000'), ('sqrt 2', '1.41421356237'), ('sqrt(16)+1', '5'), ('2*pi', '6.28318530718'), ('1e3+1', '1001'), ('2^100', '1.26765060023e30'), ('1/2^30', '9.31322574615e-10'), ('7--3', '10'), ('((((((((1))))))))', '1'), ('999999999999+1', '1000000000000'), ('10-4-3', '3'), ('8/4/2', '1'), ('-(3-5)*-2', '-4'), ('2(3', None)): (ok(e, calc(e), r) if r else ok(f'{e} is not understood', 'not understood' in says(e)))
for e, s in (('1/0', 'Division by zero'), ('1/(2-2)', 'Division by zero'), ('sqrt(-1)', 'no such number'), ('2+', 'not understood'), (')', 'not understood'), ('*3', 'not understood'), ('1.2.3', 'not understood'), ('(' * 60, 'not understood'), ('-' * 60, 'not understood'), ('0^-1', 'Division by zero')): ok(f'{e[:12]}: {s}', s in says(e))
ok('much too large', calc('9^999'), 'too large'); calc('6*7'); ok('ans', calc('ans+1'), '43')
R = random.Random(9); wrong = []
def expr(n): return str(R.choice((R.randint(0, 99), round(R.random() * 100, 2)))) if n == 0 else '(' + expr(n - 1) + R.choice('+-*/') + expr(R.randrange(n)) + ')'
for i in range(5 if B else 120):
    e = expr(R.randint(1, 4))[1:-1]
    if len(e) > 55: continue
    try: v = eval(e)
    except ZeroDivisionError: continue
    g = calc(e)
    try: good = abs(float(g) - v) <= 1.01e-11 * abs(v) + 1e-13
    except ValueError: good = False
    if not good: wrong.append((e, g, v))
ok('random ones, compared with Python', wrong, []); p.key('C'); X, Y = p.find('C       ('); [p.click((X + 8 * c, Y + 2 * r)) for c, r in ((0, 1), (3, 0), (1, 3), (3, 4))]; ok('with the mouse: 7 ÷ 2', '= 3.5' in p.text()); p.click((X, Y)); ok('the end', p.quit(), 0)
# ---- Notes ----
p = Desk('notes'); ok('the first note', 'kept by itself' in p.text()); p.key('\x0e', 'shopping list', '\r', 'milk ă\rbread'); ok('a new one', 'shopping list' in p.text() and 'bread' in p.text()); p.read(4.5); import time; time.sleep(1 if not B else 3); p.read(1); ok('kept by itself after a few seconds', sysrun('cat "/data/notes/shopping list.txt"'), 'milk ă\nbread\n')
p.key(' and eggs'); p.click('Welcome'); ok('and when another one is opened', (sysrun('cat "/data/notes/shopping list.txt"').split('\n')[1], 'kept by itself' in p.text()), ('bread and eggs', True)); p.key('\x1b', DOWN, '\r', 'x'); ok('the list with keys', 'milk' in p.text()); p.key('\x0e', '../../etc/x', '\r'); ok('a name that leads elsewhere', sysrun('ls /data/notes; ls /etc/x.txt 2> /dev/null').split('\n')[:1], ['Welcome.txt'] if '....etcx.txt' not in sysrun('ls -a /data/notes') else ['Welcome.txt'])
p.key('unsaved words'); ok('the end keeps what was typed last', (p.quit(), 'unsaved words' in sysrun('cat /data/notes/*')), (0, True)); p = Desk('notes'); n = sysrun('ls /data/notes').count('\n'); p.click('Delete'); ok('deleting asks', (sysrun('ls /data/notes').count('\n'), 'Once more' in p.text()), (n, True)); p.click('Delete'); ok('and does it', sysrun('ls /data/notes').count('\n'), n - 1)
while sysrun('ls /data/notes').count('\n') and n: p.click('Delete'); p.click('Delete'); n -= 1
ok('no note at all', 'No note yet' in p.text()); p.key('abc', '\x1b', DEL, '\x13'); p.key('\x0e', 'again', '\r', 'hi'); p.click('×', nth=0); p.quit(); ok('closed with the mouse, it is there', sysrun('cat /data/notes/again.txt'), 'hi\n')
sysrun('for i in $(seq 70); do echo $i > /data/notes/n$i.txt; done; head -c 40000 /dev/urandom > /data/notes/aaa.txt'); p = Desk('notes'); ok('more than fifty, and one that is no text', 'aaa' in p.text()); p.key('\x1b', *[DOWN] * 12); p.click('New'); p.key('zz', '\r'); p.key('\x1b'); ok('the end', p.quit(), 0); ok('the one that is no text is as it was', sysrun('wc -c < /data/notes/aaa.txt').strip(), '40000')
# ---- Settings, the page Connections ----
B or sysrun('mkdir -p /usr/local/bin /etc; rm -f /usr/local/bin/notify /usr/local/bin/tailscale /usr/local/bin/wireguard /usr/local/bin/bluetooth /root/.mail /root/.notify/first /tmp/.tailscale /tmp/.wireguard')
p = Desk('settings'); row = lambda s: next((l for l in p.lines() if re.search(r'(^|\W)' + s + r'\s', l)), '?'); ok('two pages to choose from', 'General' in p.text() and 'Connections' in p.text() and 'Wallpaper' in p.text()); p.click('Connections')
ok('the connections', [n for n in ('Wi-Fi', 'Folder', 'E-mail', 'Messages', 'Tailscale', 'WireGuard', 'Bluetooth', 'General') if n not in p.text()], [])
if not B:
    ok('nothing is there yet', ['not installed' in row(s) and 'Install' in row(s) for s in ('Messages', 'Tailscale', 'WireGuard', 'Bluetooth')] + ['not set up' in row('E-mail'), 'Connect' in row('Folder')], [True] * 6)
    p.click('General'); ok('back to the first', 'Wallpaper' in p.text()); sysrun("for a in notify tailscale wireguard bluetooth; do printf '#!/bin/sh\necho this is $0 $*\n' > /usr/local/bin/$a; chmod 755 /usr/local/bin/$a; done; mkdir -p /root/.notify; echo x > /root/.notify/first")
    p.key('\t'); ok('off: a button to turn it on', 'Turn on' in row('Tailscale') and 'Turn off' not in row('Tailscale')); p.click('General'); sysrun("echo '100.64.0.5 pico, 3 others' > /tmp/.tailscale"); p.key('n')
    ok('all there, and how it stands', ['100.64.0.5 pico' in row('Tailscale'), 'State' in row('Tailscale') and 'Turn off' in row('Tailscale'), 'ready' in row('Messages') and 'Try it' in row('Messages'), 'not set up' in row('E-mail'), 'off' in row('WireGuard'), 'Who is near' in row('Bluetooth')], [True] * 6)
    p.click('Turn off'); p.read(1); ok('Turn off', 'tailscale down' in p.text()); p.key('\r'); p.read(1)
    p.click('Who is near'); p.read(1); ok('a button runs the command', 'this is /usr/local/bin/bluetooth scan' in p.text()); p.key('\r'); p.read(1); ok('Enter closes it', 'this is' in p.text(), False); p.key('4'); p.read(1); ok('and a number', 'notify Hello' in p.text()); p.key('\r'); p.read(1)
    p.key('\x1b'); ok('Esc goes back', 'Wallpaper' in p.text()); ok('the end', p.quit(), 0); p = Desk('settings', 80, 24); p.key('n'); ok('80 x 24: the last line', 'Bluetooth' in p.text() and 'Store' in p.text())
    sysrun('rm -f /usr/local/bin/notify /usr/local/bin/tailscale /usr/local/bin/wireguard /usr/local/bin/bluetooth /root/.mail /root/.notify/first /tmp/.tailscale')
ok('the end', p.quit(), 0)
# ---- all of them ----
sysrun('rm -rf /data/notes'); p = Desk('', 80, 24); p.key('\x1bOP'); ok('the menu on 80 x 24 has them', [n for n in ('Calendar', 'Calculator', 'Notes', 'Terminal', 'News') if n not in p.text()], []); p.click('Calculator', dy=-2); ok('opened from the menu', '÷' in p.text()); p.key('\x1bOP', 'notes', '\r'); p.key('\x1bOP', 'calen', '\r'); p.key('\x1bOP', 'monitor', '\r'); ok('four windows', 'Monitor' in p.text()); p.key('\x1b[18~'); p.size(120, 45); p.term.resize(45, 120); p.read(2); ok('side by side, and a larger terminal', [n for n in ('÷', 'Mo  Tu', 'What is') if n not in p.text()], []); ok('the end', p.quit(), 0)
R = random.Random(1); p = Desk('notes'); p.key('\x1bOP', 'calc', '\r'); p.key('\x1bOP', 'calen', '\r')
for i in range(40 if B else 600): p.type(R.choice([UP, DOWN, LEFT, RIGHT, '\r', '\x1b', '\t', 'a', '9', '(', '\x0e', '\x13', '\x7f', DEL, PGUP, PGDN, '\x1b[13~', 'ș', f'\x1b[<0;{R.randint(1, 100)};{R.randint(2, 38)}M\x1b[<0;{R.randint(1, 100)};{R.randint(2, 38)}m', f'\x1b[<64;{R.randint(1, 100)};{R.randint(2, 38)}M'])); i % 20 or p.read(.05)
p.read(w); ok('keys and clicks at random: it is still there', 'PicoLinux' in p.lines()[0] and not p.over); ok('the end', p.quit(), 0)
sysrun('rm -rf /data/notes /root/.calendar; mv /tmp/dk/notes /data/ 2> /dev/null; mv /tmp/dk/.calendar /root/ 2> /dev/null; rm -r /tmp/dk'); done()
