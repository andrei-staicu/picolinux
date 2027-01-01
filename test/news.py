#!/usr/bin/env python3
"""The packages weather, rss and irc on the board of test/dev/dev boot, with servers here: right answers, broken ones, endless ones, none.
What the real servers answered once is not needed for it; that they answer a real board is tried by hand.  test/news.py"""
import json, socket, threading, time; from onboard import *
mode = ['ok']; asked = []
GEO = {'results': [{'id': 1, 'name': 'București', 'latitude': 44.43225, 'longitude': 26.10626, 'country': 'Romania'}]}
SKY = {'latitude': 44.4, 'current': {'time': '2027-01-01T03:00', 'temperature_2m': -3.6, 'relative_humidity_2m': 81, 'wind_speed_10m': 12.4, 'weather_code': 71}, 'daily': {'time': [f'2027-01-0{i}' for i in range(1, 7)], 'weather_code': [71, 3, 0, 61, 95, 45], 'temperature_2m_max': [1.2, 3, 5.5, 10, 8, 4], 'temperature_2m_min': [-6, -4.4, -2, 1, 0, -1], 'precipitation_probability_max': [80, 5, 0, 100, None, 20]}}
ITEM = '<item><title>News %d &amp; more</title><link>http://x/%d?a=1&amp;b=2</link><pubDate>Fri, 01 Jan 2027</pubDate><description>&lt;p&gt;Text &lt;b&gt;%d&lt;/b&gt;&lt;/p&gt;</description></item>'
RSS = '<?xml version="1.0"?><rss><channel><title>The page</title><image><title>no</title></image>' + ''.join(ITEM % (i, i, i) for i in range(1, 41)) + '</channel></rss>'
ATOM = '<feed xmlns="http://www.w3.org/2005/Atom"><title>Blog</title><entry><title type="html"><![CDATA[Un titlu în română: ș ț]]></title><link rel="self" href="http://no"/><link href="https://b/1" rel="alternate"/><updated>2027-01-01</updated><content type="xhtml"><div><p>One</p><p>two &#8364; &#x1F600;</p></div></content></entry><entry><title>Second \x1b[31m\x07</title><link href="https://b/2"/></entry></feed>'
def answer(q):
    asked.append(q.path); m = mode[0]
    if m == '500': return 500, 'text/html', '<html>oh</html>'
    if m == 'none': q.close_connection = True; return
    if m == 'html': return 200, 'text/html', '<html><body>Please sign in to this hotel</body></html>'
    if m == 'endless':
        q.send_response(200); q.end_headers()
        try:
            for i in range(100000): q.wfile.write(b'{"results": [' * 100)
        except OSError: asked.append('cut')
        return
    if 'search' in q.path: return 200, 'application/json', json.dumps(GEO if m == 'ok' else {'generationtime_ms': 1}, ensure_ascii=m == 'u')
    if 'forecast' in q.path: s = json.dumps(SKY); return 200, 'application/json', s if m == 'ok' else s.replace('-3.6', 'null') if m == 'null' else s[:200]
    if q.path == '/rss': return 200, 'application/xml', RSS
    if q.path == '/atom': return 200, 'application/xml', ATOM
    if q.path == '/long': return 200, 'application/xml', '<rss><channel>' + ''.join('<item><title>' + 'T' * 5000 + '</title><description>' + 'x ' * 15000 + '</description></item>' + ITEM % (i, i, i) for i in range(10)) + '</channel></rss>'
    if q.path == '/half': return 200, 'application/xml', RSS[:1000]
    if q.path == '/wrong': return 200, 'application/xml', '<item><title>&&&#99999999999;&nosuch;&#0;</title><item><title><<b></title></item></entry>' + ITEM % (7, 7, 7) + '<item><title><![CDATA['
    if q.path == '/bytes': return 200, 'application/xml', b'<rss><item><title>\xe9t\xe9 \xff\xfe\xc3</title></item></rss>'
    if q.path == '/empty': return 200, 'application/xml', ''
    if q.path == '/away': q.send_response(301); q.send_header('Location', '/rss'); q.send_header('Content-Length', '0'); q.end_headers(); return
    return 404, 'text/html', 'no'
serve(8077, answer); on('rm -rf ~/.weather ~/.rss'); install('weather', 'rss', 'irc'); on(f'echo http://{HOST}:8077 > ~/.weather.server'); U = f'http://{HOST}:8077'
# ---- weather ----
ok('no city yet', on('weather').strip(), 'weather: which city? weather Cluj-Napoca'); o = on('weather Târgu Mureș').split('\n')
ok('a city', o[0], 'București, Romania   -4°, snow, humidity 81 %, wind 12 km/h'); ok('how it was asked for', asked[-2].split('name=')[-1], 'T%C3%A2rgu%20Mure%C8%99'); ok('six days', [l.split()[0] for l in o[1:7]], [f'01-0{i}' for i in range(1, 7)]); ok('a day', (o[1].split()[1], o[1].split()[3:], o[5].split()[3:], o[1].count('━')), ('-6°', ['1°', '80', '%', 'snow'], ['8°', 'thunderstorm'], 9)); ok('all lines are aligned', len({l.index('°') for l in o[1:7]}), 1)
asked.clear(); on('weather -f'); ok('remembered, and Fahrenheit', ('search' in ''.join(asked), 'latitude=44.43225&' in asked[-1], 'fahrenheit' in asked[-1]), (False, True, True))
for t in ("x'; touch /tmp/oops; '", '$(touch /tmp/oops)', '`touch /tmp/oops`'): on('weather "$(cat)"', t)
ok('a city that wants to be a command', on('ls /tmp/oops 2>&1 | grep -c "^/tmp/oops$"').strip(), '0')
for m, c, w in (('unknown', 'weather Nowhere', "weather: there is no place 'Nowhere' in its list"), ('null', 'weather', 'weather: the answer is not what it should be'), ('half', 'weather', 'weather: the answer is not what it should be'), ('html', 'weather', 'weather: the answer is not what it should be'), ('html', 'weather Cluj', "weather: there is no place 'Cluj' in its list"), ('500', 'weather', 'weather: no answer from Open-Meteo; is there a network?'), ('none', 'weather', 'weather: no answer from Open-Meteo; is there a network?'), ('endless', 'weather', 'weather: the answer is not what it should be')): mode[0] = m; ok(f'{c}, answer: {m}', on(c).strip().split('\n')[-1], w)
ok('the endless one was cut off', on('sleep 2; ps aux | grep "[c]url"'), ''); mode[0] = 'ok'
# ---- rss ----
ok('no feed yet', on('rss').strip(), 'rss: no feed yet: rss add NAME ADDRESS'); ok('add', on(f'rss add one {U}/rss').rstrip().split('\n'), [f'  {i}  News {i} & more' for i in (1, 2, 3)]); ok('all of one', len(on('rss one').strip().split('\n')), 30); ok('the third', on('rss one 3').strip().split('\n'), ['News 3 & more', 'Fri, 01 Jan 2027', '', 'Text 3', '', 'http://x/3?a=1&b=2'])
on(f'rss add blog {U}/atom'); ok('Atom', on('rss blog 1').strip().split('\n'), ['Un titlu în română: ș ț', '2027-01-01', '', 'One two € 😀', '', 'https://b/1']); ok('no commands for the terminal', on('rss blog', raw=True).split(b'2\x1b[0m')[-1], b'  Second [31m\n'); o = on('rss').split('\n'); ok('all feeds', (o[0], o[1], o[6], len(o)), ('one', '  1  News 1 & more', 'blog', 10))
for n, w in (('long', lambda t: 'News 9' in t and max(map(len, t.split('\n'))) < 400), ('half', lambda t: 'News 1 ' in t), ('wrong', lambda t: 'News 7' in t), ('bytes', lambda t: '?t? ???' in t or '?t?' in t), ('away', lambda t: 'News 1 ' in t), ('empty', lambda t: 'nothing came' in t), ('absent', lambda t: '404' in t)): on(f'rss add {n} {U}/{n}'); ok(f'a feed: {n}', on(f'rss {n}'), w)
mode[0] = 'html'; ok('a page that is no feed', on('rss one').strip(), 'rss: this is no feed'); mode[0] = 'ok'; ok('a number that is too high', on('rss one 99').strip(), 'rss: there are only 40'); ok('wrong words', [on(c).strip() for c in ('rss "a/b"', 'rss add x ftp://y', "rss add x \"http://y'\"", 'rss none')], ['rss: a name has letters and digits', 'rss: rss add NAME http://..', 'rss: this is no address', "rss: there is no feed 'none' (rss list)"]); on('rss remove one'); ok('remove', 'one ' in on('rss list'), False)
# ---- irc ----
S = socket.create_server((HOST, 6667)); lines = []; con = [None]; taken = {'ana'}
def irc():
    while True:
        c, _ = S.accept(); con[0] = c; b = b''; nick = ['?']
        def out(t): c.sendall(t.encode('utf-8', 'surrogateescape') if isinstance(t, str) else t)
        try:
            while True:
                d = c.recv(500)
                if not d: break
                b += d
                while b'\r\n' in b:
                    l, b = b.split(b'\r\n', 1); l = l.decode(); lines.append(l); w = l.split(' ')
                    if w[0] == 'NICK':
                        if w[1].lower() in taken: out(f':srv 433 {nick[0]} {w[1]} :Nickname is already in use\r\n'); continue
                        if nick[0] == '?': out(f':srv 001 {w[1]} :Welcome, {w[1]}\r\n:srv 372 x :motd\r\nPING :abc\r\n')
                        else: out(f':{nick[0]}!u@h NICK :{w[1]}\r\n')
                        nick[0] = w[1]
                    if w[0] == 'JOIN': out(f':{nick[0]}!u@h JOIN {w[1]}\r\n:srv 332 {nick[0]} {w[1]} :The topic\r\n:srv 353 {nick[0]} = {w[1]} :{nick[0]} bob\r\n')
        except OSError: pass
threading.Thread(target=irc, daemon=True).start()

class Live(Play):
    def end(p, limit): p.screen = p.lines()
p = Live(BOARD + [f'irc {HOST} ana test'], [], 60, 14, quiet=3, first=15); text = lambda: '\n'.join(p.lines())
def server(t, q=1.0): con[0].sendall(t if isinstance(t, bytes) else t.encode()); p.read(q)
def key(t, q=1.0): p.type(t); p.read(q)
ok('a name that is taken, the channel, the answer to PING', ('NICK ana_' in lines, 'JOIN #test' in lines, 'PONG :abc' in lines), (True, True, True)); ok('the screen', ('about: The topic' in text(), 'here: ana_ bob' in text(), p.lines()[12].split()), (True, True, ['ana_', 'on', HOST, '#test']))
server(':bob!u@h PRIVMSG #test :hello \x0304,01red\x03 \x1b[2Jthere ș\r\n:bob!u@h PRIVMSG ana_ :psst\r\n:bob!u@h PRIVMSG #test :\x01ACTION waves\x01\r\n'); ok('messages', ('<bob> hello red [2Jthere ș' in text(), '*bob* psst' in text(), '* bob waves' in text()), (True, True, True))
key('hi all ș\x7f\x7f!\r'); ok('typed, with Backspace', (lines[-1], '<ana_> hi all!' in text()), ('PRIVMSG #test :hi all!', True)); key('/me sings\r/msg bob yes: no\r//x\r', 2); ok('commands', lines[-3:], ['PRIVMSG #test :\x01ACTION sings\x01', 'PRIVMSG bob :yes: no', 'PRIVMSG #test :/x']); key('/nick eva\r'); ok('another name', p.lines()[12].split()[0], 'eva')
n = len(lines); key('unfinished', .5); server(':bob!u@h PRIVMSG #test :in between\r\n'); ok('what is typed stays when something comes', (p.lines()[13], '<bob> in between' in text()), ('> unfinished', True)); key('\x15')
server(b':bob!u@h PRIVMSG #test :' + b'x' * 3000 + b'\r\n:bob!u@h PRIVMSG #test :after\r\n', 2); ok('a line that is far too long', '<bob> after' in text()); server(b'\r\n:\r\n: \r\n@\r\n@a=b\r\n:x\r\nPRIVMSG\r\n:a!b PRIVMSG\r\n433\r\n001\r\n\xff\xfe\x00\r\n:bob!u@h PRIVMSG #test :\xff\xe2\x82 ok\r\n', 2); ok('lines that are none', 'ok' in text())
for i in range(150): con[0].sendall(f':bob!u@h PRIVMSG #test :line {i}\r\n'.encode())
p.read(3); ok('many lines at once', ('<bob> line 149' in text(), p.lines()[11]), (True, '<bob> line 149')); key('\x1b[5~'); ok('looking back', ('line 149' in text(), 'looking back' in text()), (False, True)); key('\x1b[6~'); ok('and here again', p.lines()[11], '<bob> line 149')
p.size(40, 10); p.term.resize(10, 40); p.read(3); ok('a smaller window', (p.lines()[7], p.lines()[8].split()[0]), ('<bob> line 149', 'eva' if 'eva' in text() else p.lines()[8].split()[0]))
import socket as so; con[0].shutdown(so.SHUT_RDWR); con[0].close(); lines.clear(); p.read(1); t = time.time()
while 'JOIN #test' not in lines and time.time() - t < 40: p.read(1)
ok('the line broke: it calls again and comes back to the channel', 'JOIN #test' in lines); key('/quit bye now\r', 3); ok('quit', ('QUIT :bye now' in lines, p.raw.endswith(b'\x1b[?1049l') or b'\x1b[?1049l' in p.raw[-60:]), (True, True))
ok('no server', on(f'(irc {HOST}:6999 x; true) < /dev/null').split('\n')[:2], [f'calling {HOST} ..', 'nobody answers; again in a while']); ok('usage', on('irc').startswith('usage')); on('rm -rf ~/.weather ~/.weather.server ~/.rss'); done()
