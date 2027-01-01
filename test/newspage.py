#!/usr/bin/env python3
"""docs/news.html in a browser, with answers of GitHub made up here: newspage.py [PICTURE.png]. Needs playwright and Chrome."""
import json, os, sys, threading, http.server, functools
from playwright.sync_api import sync_playwright
D = os.path.join(os.path.dirname(os.path.realpath(__file__)), '..'); bad = 0
class Q(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): pass
S = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Q, directory=D + '/docs')); threading.Thread(target=S.serve_forever, daemon=True).start()
rel = lambda tag, day, **k: dict(tag_name=tag, name=tag, published_at=day + 'T10:00:00Z', draft=False, prerelease=True, body='') | k
def ok(n, got, want):
    global bad
    if got == want: print('ok   ', n)
    else: bad += 1; print('FAIL ', n, '\n  got ', got, '\n  want', want)
with sync_playwright() as p:
    b = p.chromium.launch(executable_path=os.environ.get('CHROME', '/usr/bin/google-chrome'), args=['--no-sandbox'])
    def page(releases, news, width=1280, shot=None):
        g = b.new_page(viewport=dict(width=width, height=900)); errors = []; g.on('pageerror', lambda e: errors.append(str(e)))
        say = lambda v, t: (lambda r: r.fulfill(status=v, body='') if isinstance(v, int) else r.fulfill(body=v, content_type=t, headers={'access-control-allow-origin': '*'}))
        g.route('https://api.github.com/**', say(releases if isinstance(releases, int) else json.dumps(releases), 'application/json')); g.route('https://raw.githubusercontent.com/**', say(news, 'text/plain'))
        g.goto(f'http://127.0.0.1:{S.server_port}/news.html'); g.wait_for_function("!document.getElementById('say').textContent.startsWith('Asking')")
        o = g.evaluate("({all: [...document.querySelectorAll('article')].map(a => [a.querySelector('h2').textContent, a.querySelector('time')?.textContent || '', a.querySelectorAll('li').length, !!a.querySelector('.new')]), say: document.getElementById('say').textContent, wide: document.documentElement.scrollWidth > innerWidth, html: document.getElementById('list').innerHTML})")
        if shot: g.evaluate('document.fonts.ready'); g.screenshot(path=shot)
        g.close(); ok('  no error in the page, nothing wider than it', (errors, o['wide']), ([], False)); return o
    real = open(D + '/user/share/news.txt', encoding='utf-8').read(); R = [rel('v1.14', '2026-12-20'), rel('v1.14.1', '2026-12-28'), rel('v1.13.0', '2026-12-10')]
    o = page(R, real); ok('only published versions, the newest first', [a[:2] + a[3:] for a in o['all']], [['1.14.1', '28 December 2026', True], ['1.14', '20 December 2026', False], ['1.13.0', '10 December 2026', False]]); ok('with what they brought', [a[2] > 0 for a in o['all']], [True] * 3)
    o = page(R + [rel('v1.15', '2027-01-02')], real, 1280, sys.argv[1] if len(sys.argv) > 1 else None); ok('a new release appears by itself', o['all'][0][0::3], ['1.15', True]); ok('words in ` are code', '<code>store</code>' in o['html'], True)
    o = page(R + [rel('v9', '2027-02-02'), rel('v10', '2027-02-03', draft=True), rel('v8', '2027-02-01', prerelease=False)], real); ok('no news for it: a link; drafts stay out', o['all'][:2], [['9', '2 February 2027', 0, True], ['8', '1 February 2027', 0, False]])
    o = page(403, real); ok('GitHub gives no releases: the list without dates', (len(o['all']) > 4, o['all'][0][1], 'dates' in o['say']), (True, '', True))
    o = page(R, 404); ok('no list: the releases with links', [a[2] for a in o['all']], [0, 0, 0]); o = page(500, 500); ok('nothing at all: says so', (o['all'], 'does not answer' in o['say']), ([], True))
    o = page([rel('v1', '2027-01-01')], '= 1\n- <img src=x onerror=alert(1)> and `<b>` and one ` alone\n  goes on\n'); ok('text stays text', '&lt;img src=x' in o['html'] and '<code>&lt;b&gt;</code> and one ` alone goes on' in o['html'], True)
    page(R, real, 360); b.close()
print('all good' if not bad else f'{bad} FAILED'); sys.exit(bad > 0)
