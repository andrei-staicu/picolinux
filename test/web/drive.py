"""WebLyne in an emulated terminal: python3 test/web/drive.py DIR/run.sh (DIR from test/dev/dev pc)"""
import os, pty, sys, time, select, struct, fcntl, termios, pyte
class T:
    def __init__(s, cmd, w=80, h=24):
        s.w, s.h = w, h; s.scr = pyte.Screen(w, h); s.st = pyte.ByteStream(s.scr); s.raw = b''; s.pid, s.fd = pty.fork()
        if not s.pid: time.sleep(.1); os.execvp(cmd[0], cmd)
        s.size(w, h)
    def size(s, w, h): fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', h, w, 0, 0)); s.scr.resize(h, w); s.w, s.h = w, h
    def wait(s, quiet=.4, most=10):
        e = time.time() + most
        while time.time() < e and select.select([s.fd], [], [], quiet)[0]:
            try: d = os.read(s.fd, 65536)
            except OSError: s.fd_dead = 1; return s
            s.raw += d; s.st.feed(d)
        return s
    def key(s, k, quiet=.4): os.write(s.fd, k.encode()); return s.wait(quiet)
    def until(s, t, most=60):
        e = time.time() + most
        while not s.has(t) and time.time() < e: s.wait(.3, 1)
        return s.has(t)
    def has(s, t): return any(t in l for l in s.scr.display)
    def find(s, t): return next((l.index(t), y) for y, l in enumerate(s.scr.display) if t in l)
    def click(s, t): x, y = s.find(t); return s.key('\x1b[<0;%d;%dM\x1b[<0;%d;%dm' % (x+2, y+1, x+2, y+1))
    def show(s): print('\n'.join(s.scr.display)); return s
if __name__ == '__main__':
    bad = 0; here = os.path.dirname(os.path.abspath(__file__)); run = sys.argv[1]; root = os.path.dirname(run) + '/r/root/'
    def ok(n, v):
        global bad; bad += not v; print('ok   ' if v else 'FAIL ', n, flush=True); 
        if not v: t.show()
    open(root + 'page.html', 'w').write(open(here + '/page.html').read()); open(root + 'other.html', 'w').write('<title>Other</title>' + ''.join('<p>paragraph %d <a href=page.html>back to it</a>' % i for i in range(300)))
    open(root + 'toc.html', 'w').write('<title>Toc</title><a href=#c40>Chapter 40</a> <a href=#c1>Chapter 1</a>' + ''.join('<h2 id=c%d>About %d</h2>%s' % (i, i, 'words ' * 90) for i in range(80)))
    t = T([run, '-c', 'cd /root; rm -f .bookmarks; weblyne page.html']); t.wait(1); ok('title and text', t.has('A test & more') and t.has('First heading'))
    ok('no command of the page reaches the terminal', b'\x1b[31m' not in t.raw and b'\xc2\x9b' not in t.raw and '\u202e'.encode() not in t.raw)
    t.key('\t'); ok('Tab chooses a link, the address is below', 'other.html?a=1&b=2' in t.scr.display[-1]); t.key('\t'); ok('the next one', '/root' in t.scr.display[-1]); t.key('\x1b[Z'); ok('and back', 'other.html' in t.scr.display[-1])
    t.key('/quoted\r'); ok('finds a text', t.has('quoted')); t.key('G'); ok('the end', t.has('evil')); y = t.find('[ ] ( )')[1] if t.has('[ ] ( )') else t.find('( ) first')[1]
    ok('a box and a password', t.has('[x]') and t.has('***') and not t.has('hush')); t.click('( ) first'); ok('a round button', t.has('(*) first') and t.has('( ) second')); t.click('abc'); ok('a field asks', t.has('Text:')); t.key('\x15h\xe9llo w\r'); ok('it keeps what was typed', t.has('h\xe9llo w'))
    t.key('g'); t.key('other.html\r'); ok('an address', t.has('paragraph 0')); t.key(' '); ok('a page further', not t.has('paragraph 0 ')); t.key('G'); ok('its end', t.has('paragraph 299')); t.click('back to it'); ok('a click follows', t.has('First heading')); t.key('b'); ok('back, to the same place', t.has('paragraph 299'))
    t.size(40, 12); t.wait(1.2); ok('another size, the same place', t.has('paragraph 29')); t.size(120, 40); t.wait(1.2); ok('and larger', t.has('paragraph 299')); t.size(80, 24); t.wait(1)
    t.key('g'); t.key('toc.html\r'); t.click('Chapter 40'); ok('a place in the page', t.scr.display[1].startswith('About 40')); t.key('b'); ok('and back up', t.has('Chapter 1')); t.key('g'); t.key('toc.html#c55\r'); ok('an address with a place', t.scr.display[1].startswith('About 55')); t.key('g'); t.key('other.html\r')
    t.key('m'); t.key('~'); ok('the start page has it', t.has('Other') and t.has('Wikipedia')); t.key('h'); ok('help', t.has('Keys')); t.key('b'); t.key('g'); t.key('nothing.html\r', 2); t.key('q', 1); ok('leaves the terminal as it was', b'\x1b[?1049l' in t.raw and b'\x1b[?1000l' in t.raw)
    open(root + 'table.html', 'w').write('<title>Tables</title><h1>Top</h1><p>' + 'word ' * 60 + '<code>led on</code> &alpha;&Omega; &le; <table><tr><th>Board<th>RAM<th>Good for<tr><td>Pico<td>264 KB<td>' + 'small things ' * 9 + '<tr><td>Pico 2 W<td><a href=x>520 KB</a><td>more<tr><td colspan=2>both<td>yes</table><h3>Below</h3><dl><dt>Term<dd>meaning</dl><table><tr><td>a<p>b<td>c</table>' + '<p>x' * 40)
    t = T([run, '-c', 'cd /root; rm -f .bookmarks; weblyne table.html'], 120, 40); t.wait(1); d = t.scr.display; at = [[i for i, c in enumerate(l) if c == '\u2502'] for l in d]
    rows = [at[t.find(x)[1]] for x in ('Board', 'Pico  ', 'Pico 2 W')]; ok('the columns of a table stand below each other', len(rows[0]) == 2 and rows[0] == rows[1] == rows[2]); y = t.find('both')[1]; ok('a cell over two columns', at[y] == rows[0][1:])
    y = t.find('Pico  ')[1] + 1; ok('a long cell goes on in its column', d[y][:rows[0][1]+2].strip() == '' and d[y][rows[0][1]+2] != ' '); ok('text is not wider than 96', all(len(l.rstrip()) <= 96 for l in d if 'word word' in l)); ok('more names of characters', t.has('led on \u03b1\u03a9 \u2264'))
    t.key(']'); ok('the next heading', t.scr.display[1].startswith('Below')); t.key('['); ok('and the one before', t.has('Top'))
    t.size(50, 40); t.wait(1.2); ok('narrow, it still can be read', t.has('520 KB') and t.has('more')); t.size(120, 40); t.wait(1.2)
    t.key('m'); t.key('m'); ok('a page is taken out of the list again', t.has('taken out')); t.key('~'); ok('it is gone', not t.has('Tables')); t.key('q', 1)
    import subprocess; o = subprocess.run([run, '-c', 'cd /root; weblyne -d table.html'], capture_output=True, text=True).stdout.split('\n'); r = [[i for i, c in enumerate(l) if c == '\u2502'] for l in o if l.startswith(('Board', 'Pico'))]; ok('-d: the same as text', len(r) == 3 and r[0] == r[1] == r[2])
    sys.exit(bad > 0)
