#!/usr/bin/env python3
"""pages.py ADDRESS [PICTURES]: the packages with a page (drop, notes, house, poll, stock) on a running board: what they answer, and with
Playwright and Chrome the pages themselves, also at 360 points; PICTURES is a folder for what they look like"""
import json, os, random, subprocess, sys, tempfile, time, urllib.error, urllib.request
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); A = sys.argv[1]; P = sys.argv[2] if len(sys.argv) > 2 else None; bad = 0; T = tempfile.mkdtemp()
def ok(what, got, want=True):
    global bad
    good = got == want; print('ok   ' + what if good else f'FAIL {what}: {got!r} instead of {want!r}', flush=True); bad |= not good
def ssh(cmd, data=None, t=90):
    return subprocess.run(['sshpass', '-p', 'moonlight', 'ssh', '-o', 'StrictHostKeyChecking=no', '-o', 'UserKnownHostsFile=/dev/null', '-o', 'LogLevel=ERROR', 'root@' + A, cmd], input=data, stdout=subprocess.PIPE, timeout=t).stdout
def ask(page, what, *parts, method='POST'):	# the answer, or its number when it is not 200
    body = b'\n'.join(p if isinstance(p, bytes) else p.encode() for p in parts)
    for i in range(5):
        try: r = urllib.request.urlopen(urllib.request.Request(f'http://{A}/{page}/api?{what}', body if method == 'POST' else None, method=method), timeout=60).read(); break
        except urllib.error.HTTPError as e:
            if e.code != 503: return e.code
        except (ConnectionError, urllib.error.URLError): pass
        time.sleep(1)
    else: return 'no answer'
    try: return json.loads(r)
    except ValueError: return r
K = 'open sesame'; names = ['drop', 'notes', 'house', 'poll', 'stock']
for n in names:
    subprocess.run([sys.executable, D + '/kit/picobuild', f'{D}/packages/{n}/{n}.c', '-o', f'{T}/{n}'], check=True, stdout=subprocess.DEVNULL)
    ssh(f'cat > /usr/local/bin/{n}; chmod 755 /usr/local/bin/{n}; mkdir -p /usr/local/share/{n}', open(f'{T}/{n}', 'rb').read()); ssh(f'cat > /usr/local/share/{n}/index.html', open(f'{D}/packages/{n}/index.html', 'rb').read())
ssh('cat > /usr/local/share/house/house.txt', open(D + '/packages/house/house.txt', 'rb').read())
r = ssh(f"for n in drop notes poll stock; do $n on '{K}'; done; house on").decode(); ok('they are switched on', all(f'.local/{n}/' in r for n in names)); ok('the password is not stored', ssh(f'grep -c "{K}" /data/*/.password; grep -c . /data/*/.password').decode().count(':0') == 4)
ok('a wrong password', [ask(n, 'list', 'wrong') for n in ('drop', 'notes', 'stock', 'poll')], [403] * 4); ok('no password', ask('drop', 'list', ''), 403); ok('only with POST', ask('drop', 'list', method='GET'), 405)
# drop
b = random.randbytes(200000); t0 = time.time(); ok('drop: a file goes there', ask('drop', 'put', K, 'photo one.jpg', b), b'photo one.jpg\n'); print(f'     200 KB in {time.time() - t0:.1f} s'); ok('drop: and comes back', ask('drop', 'get', K, 'photo one.jpg\n') == b); ok('drop: it is on the board', ssh("md5sum < '/data/drop/photo one.jpg'").split()[0].decode() == __import__('hashlib').md5(b).hexdigest())
ok('drop: the same name again', ask('drop', 'put', K, 'photo one.jpg', b'x\ny\n'), b'photo one-2.jpg\n'); ok('drop: an empty one, and letters of others', ask('drop', 'put', K, 'străzi ß.txt\n'), 'străzi ß.txt\n'.encode()); r = ask('drop', 'list', K); ok('drop: the list', sorted(f[:2] for f in r['files']), [['photo one-2.jpg', 4], ['photo one.jpg', 200000], ['străzi ß.txt', 0]])
ok('drop: names that lead elsewhere', [ask('drop', 'put', K, n, 'x') for n in ('../x', '.password', '/etc/x', '')], [400] * 4); ok('drop: no way to the password', ask('drop', 'get', K, '.password\n'), 404); ok('drop: more than there is room for', ask('drop', 'put', K, 'big', b'\0' * 2100000) in (507, 'no answer')); ok('drop: a text', ask('drop', 'text', K, 'one "two"\n\\three')['text'], 'one "two"\n\\three')
ok('drop: nothing half stays', ssh('ls -A /data/drop | grep -c part').strip(), b'0'); ok('drop: deleted', len(ask('drop', 'del', K, 'photo one.jpg\n')['files']), 2)
# notes
text = '# Shopping\n- [ ] milk\n- [x] bread\n\nSee [[The garden]] and "this" \\ that, ăîșț'
m = ask('notes', 'put', K, 'House', 'new', text).decode().strip(); ok('notes: a page', ask('notes', 'get', K, 'House\n'), {'mark': m, 'text': text}); ok('notes: it is a plain file', ssh('cat /data/notes/House.txt').decode(), text)
m2 = ask('notes', 'put', K, 'House', m, text.replace('[ ]', '[x]')).decode().strip(); ok('notes: two at the same time', ask('notes', 'put', K, 'House', m, 'other'), 409); ok('notes: the name is taken', ask('notes', 'put', K, 'House', 'new', 'x'), 409); ok('notes: the version before', ask('notes', 'old', K, 'House\n')['text'], text)
ask('notes', 'put', K, 'The garden', 'new', 'Tomatoes want water.\nAnd light.'); ok('notes: search', ask('notes', 'find', K, 'WATER\n'), [['The garden', 'Tomatoes want water.']]); ok('notes: in names, too', sorted(x[0] for x in ask('notes', 'find', K, 'garden\n')), ['House', 'The garden']); ok('notes: another name', [ask('notes', 'ren', K, 'The garden', 'Garden\n'), ask('notes', 'get', K, 'The garden\n')], [b'', 404]); ask('notes', 'ren', K, 'Garden', 'The garden\n')
big = 'line of text\n' * 3000; ok('notes: 39 KB', ask('notes', 'put', K, 'Long', 'new', big) not in (413, 507) and ask('notes', 'get', K, 'Long\n')['text'] == big); ok('notes: too much', ask('notes', 'put', K, 'Longer', 'new', big * 2), 413); ok('notes: deleted, and back', [ask('notes', 'del', K, 'Long', ask('notes', 'get', K, 'Long\n')['mark'] + '\n'), ask('notes', 'get', K, 'Long\n'), ask('notes', 'old', K, 'Long\n')['text'] == big], [b'', 404, True]); ok('notes: names that lead elsewhere', [ask('notes', 'get', K, n + '\n') for n in ('../etc/passwd', '.password', 'a/b')], [400] * 3)
# house
ssh('cat > /data/house/house.txt', 'title Our house\npart Board\nvalue Temperature = temp\nvalue Broken = nothinglikethis\nvalue Slow = sleep 60\nvalue Quote = echo \'a "b" \\c\'\nlink Router = http://192.168.1.1\ngraph Outside = /outside.csv\npart Machines\nlookout\n'.encode()); ssh('rm -f /tmp/lookout'); r = ask('house', 'look', ''); v = {i[1]: i[2] for i in r['items'] if i[0] == 'value'}
ok('house: values', [v['Temperature'][-1:], 'not found' in v['Broken'], v['Slow'], v['Quote']], ['C', True, 'no answer', 'a "b" \\c']); ok('house: without lookout', r['items'][-1][0], 'text'); ssh("printf '1\\trouter\\tthe beginning\\n0\\tprinter\\t27.12. 14:05\\n' > /tmp/lookout"); ok('house: what lookout has seen', ask('house', 'look', '')['items'][-2:], [['place', 'router', 1, 'the beginning'], ['place', 'printer', 0, '27.12. 14:05']]); ok('house: nothing stays in /tmp', ssh('ls /tmp | grep -c house').strip(), b'0')
# poll
ok('poll: nothing yet', ask('poll', 'now', 'aa\n'), {'id': 0}); q = ask('poll', 'ask', K, 'Which one is "faster"?', 'A list', 'A dictionary', 'Both, the same\n'); i = q['id']; ok('poll: a question', [q['open'], q['answers'], q['count']], [1, ['A list', 'A dictionary', 'Both, the same'], [0, 0, 0]])
for n in range(12): ask('poll', 'vote', f'{n + 1:08x}', f'{i} {n % 3 // 2 + (n > 8)}\n')
r = ask('poll', 'vote', '00000001', f'{i} 2\n'); ok('poll: a vote, and another mind', [r['total'], r['mine'], 'count' in r], [12, 2, False]); ok('poll: the one who asks sees more', ask('poll', 'teach', K + '\n')['count'], [5, 5, 2]); ok('poll: only with the password', ask('poll', 'teach', 'x\n'), 403); r = ask('poll', 'stop', K + '\n'); ok('poll: closed', [r['open'], ask('poll', 'vote', 'ff', f'{i} 1\n'), ask('poll', 'now', '3\n')['count']], [0, 409, [5, 5, 2]])
ok('poll: the results stay', ssh('cat /data/poll/results.csv').decode().split(',', 1)[1], '"Which one is ""faster""?","A list",5,"A dictionary",5,"Both, the same",2\n'); ok('poll: one answer is no question', ask('poll', 'ask', K, 'What?', 'this\n'), 400)
# stock
r = [ask('stock', 'set', K, '', l + '\n') for l in ('M3 x 10 screws,Drawer 3,140,50,', '"Resistors, 10k",Drawer 1,35,50,1/4 W', 'Solder,Shelf,2,1,')]; L = r[-1].decode().split('\n'); ok('stock: three things', L[0] == 'name,place,count,least,note' and len(L) == 5); r = ask('stock', 'set', K, 'Solder,Shelf,2,1,', 'Solder,Shelf,1,1,\n'); ok('stock: one less', b'Solder,Shelf,1,1,\n' in r and b'2,1,\n' not in r); ok('stock: somebody was faster', ask('stock', 'set', K, 'Solder,Shelf,2,1,', 'x\n'), 409); ok('stock: in the terminal', ssh('stock drawer').decode().count('\n'), 2)
from concurrent.futures import ThreadPoolExecutor
with ThreadPoolExecutor(3) as e: list(e.map(lambda n: ask('stock', 'set', K, '', f'thing {n},Box,1,,\n'), range(9)))
ok('stock: three at the same time', ssh('grep -c ^thing /data/stock/stock.csv; ls -A /data/stock').split(), [b'9', b'.password', b'stock.csv']); ssh("sed -i /^thing/d /data/stock/stock.csv; chown www:www /data/stock/stock.csv")
# the pages in a browser
try: from playwright.sync_api import sync_playwright
except ImportError: print('     no Playwright, no browser'); sys.exit(bad)
ssh("mkdir -p /root/www; cat > /root/www/outside.csv", ''.join(f'{1767000000 + 600 * k} {8 + 5 * __import__("math").sin(k / 23) + k % 3 * .1:.1f}\n' for k in range(144)).encode()); ssh("printf '1\\trouter\\tthe beginning\\n1\\tNAS\\t26.12. 09:12\\n0\\tprinter\\t27.12. 14:05\\n' > /tmp/lookout"); ssh('cat > /data/house/house.txt', b'title Our house\npart This board\nvalue Temperature = temp\nvalue Free memory = free | awk \'/Mem/ { print $NF " KB" }\'\nvalue On for = uptime -p | sed \'s/^up //; s/,.*//\'\ngraph Outside = /outside.csv\npart Machines\nlookout\npart Links\nlink Router = http://192.168.1.1\nlink Notes = /notes/\nlink Stock = /stock/\n')
with sync_playwright() as p:
    c = p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--no-sandbox', '--no-proxy-server'])
    def look(name, w, light=False, key=True, hash=''):
        x = c.new_context(viewport={'width': w, 'height': 780}, accept_downloads=True); g = x.new_page(); g.errors = []; g.on('pageerror', lambda e: g.errors.append(str(e))); g.set_default_timeout(40000)
        x.add_init_script(f"if(!localStorage.set){{localStorage.set=1;localStorage.light='{'1' if light else ''}';{f'localStorage.{name}key={json.dumps(K)};' if key else ''}}}"); g.goto(f'http://{A}/{name}/{hash}'); return g
    def shot(g, name):
        wide = g.evaluate('document.documentElement.scrollWidth - innerWidth'); ok(f'{name}: nothing sticks out, no errors', [wide <= 0, g.errors], [True, []])
        if P: os.makedirs(P, exist_ok=True); g.screenshot(path=f'{P}/{name}.png', full_page=True)
    g = look('drop', 360, key=False); g.fill('#key', 'wrong one'); g.click('#gate button'); g.wait_for_selector('text=This password is wrong'); shot(g, 'drop-password'); g.fill('#key', K); g.click('#gate button'); g.wait_for_selector('#list li button'); ok('a password in the browser', g.locator('#list li').count(), 2)
    g.set_input_files('#file', [{'name': 'plan of the garden.pdf', 'mimeType': 'application/pdf', 'buffer': b[:90000]}, {'name': 'notes.txt', 'mimeType': 'text/plain', 'buffer': b'hello'}]); g.wait_for_selector('#list >> text=notes.txt'); g.wait_for_selector('#list >> text=plan of the garden.pdf')
    with g.expect_download() as d: g.locator('#list li', has_text='plan of the garden').get_by_text('Download').click()
    ok('drop: a download in the browser', open(d.value.path(), 'rb').read() == b[:90000]); g.locator('#list li', has_text='photo one-2').get_by_text('Delete').click(); g.get_by_text('Really?').click(); g.wait_for_function("document.querySelectorAll('#list li').length==3"); g.fill('#text', 'Wi-Fi for guests: ask Ana'); g.click('#save'); g.wait_for_selector('text=Saved.'); shot(g, 'drop-360'); g = look('drop', 900, True); g.wait_for_selector('#list li button'); shot(g, 'drop-light')
    g = look('notes', 360); g.wait_for_selector('#list a'); shot(g, 'notes-list-360'); g.click('#list >> text=House'); g.wait_for_selector('#page input'); g.locator('#page input').nth(1).uncheck(); time.sleep(3); ok('notes: a tick in the browser', '- [ ] bread' in ssh('cat /data/notes/House.txt').decode()); shot(g, 'notes-page-360'); g.click('#page >> text=The garden'); g.wait_for_selector('#page >> text=Tomatoes'); g.click('#change'); g.fill('#text', '# Beds\nTomatoes want **water**. Back to [[House]], on to [[Seeds]].\n\n1. dig\n2. sow\n\n```\nwater = 2 l\n```'); g.click('#edit .main'); g.wait_for_selector('#page ol'); g.click('#page >> text=Seeds'); g.wait_for_selector('#edit:not([hidden])'); g.fill('#text', 'Bought in March: <b>basil</b>'); g.click('#edit .main'); g.wait_for_selector('#page >> text=<b>basil</b>'); ok('notes: a page by a link', ssh('ls /data/notes').decode().split('\n')[:3], ['House.txt', 'Seeds.txt', 'The garden.txt'])
    g = look('notes', 1000, hash='#The%20garden'); g.wait_for_selector('#page ol'); shot(g, 'notes-wide'); g.fill('#word', 'basil'); g.press('#word', 'Enter'); g.wait_for_function("document.querySelectorAll('#list a').length==1"); g = look('notes', 1000, True, hash='#House'); g.wait_for_selector('#page input'); g.click('#change'); shot(g, 'notes-edit-light')
    for w, l in ((360, False), (900, False), (900, True)): g = look('house', w, l); g.wait_for_selector('svg'); ok('house: who is gone', g.inner_text('#sum'), 'printer is gone'); shot(g, f'house-{w}' + ('-light' if l else ''))
    t = look('poll', 1000, hash='#ask'); t.wait_for_selector('#desk:not([hidden])'); t.fill('#q', 'What does a pull-up resistor do?'); t.fill('#a', 'It makes the signal faster\nIt keeps the pin at 1 while nothing is connected\nIt protects the pin from 5 V'); shot(t, 'poll-ask'); t.click('#ask .main'); t.wait_for_selector('h2 >> text=pull-up'); g = look('poll', 360); g.wait_for_selector('button.answer'); g.locator('button.answer').nth(1).click(); g.wait_for_selector('.mine'); shot(g, 'poll-360'); i = ask('poll', 'now', '1\n')['id']
    for n in range(14): ask('poll', 'vote', f'{n + 100:08x}', f'{i} {(1, 1, 0, 1, 2)[n % 5]}\n')
    t.wait_for_selector('text=15 people'); shot(t, 'poll-teacher'); t.click('#stop'); g.wait_for_selector('.answer em', timeout=60000); ok('poll: closed on the telephone, too', [g.locator('.answer em').all_inner_texts(), g.locator('button.answer').count()], [['3 · 20 %', '10 · 67 %', '2 · 13 %'], 0]); shot(g, 'poll-closed-360')
    g = look('stock', 360); g.wait_for_selector('#list .num'); shot(g, 'stock-360'); g.locator('li', has_text='Resistors').get_by_text('+').click(); g.wait_for_selector('.num >> text=36'); g.click('#add'); g.fill('#name', 'Pico 2 W, "new"'); g.fill('#place', 'Drawer 1'); g.fill('#count', '3'); g.fill('#least', '5'); g.click('#edit .main'); g.wait_for_selector('#list >> text=Pico 2 W'); ok('stock: a new thing', b'"Pico 2 W, ""new""",Drawer 1,3,5,' in ssh('cat /data/stock/stock.csv')); g.click('#low'); ok('stock: what to buy', g.locator('#list li').count(), 2); shot(g, 'stock-buy-360'); g = look('stock', 900, True); g.wait_for_selector('#list .num'); g.click('#list >> text=Solder'); shot(g, 'stock-light'); c.close()
ssh('for n in drop notes house poll stock; do $n off; done; rm -rf /data/drop /data/notes /data/house /data/poll /data/stock /tmp/lookout /tmp/poll.votes /root/www/outside.csv; for n in drop notes house poll stock; do rm -r /usr/local/bin/$n /usr/local/share/$n; done'); ok('they leave nothing', ssh('ls /root/www /data | grep -c "drop\\|notes\\|house\\|poll\\|stock"').strip(), b'0')
sys.exit(bad)
