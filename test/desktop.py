"""Drives the desktop in an emulated terminal: keys, mouse, pictures of the screen, and how many bytes each action costs.
   test/desktop.py DIR/run.sh            scripted session (DIR from test/pc.sh, with /bin/desktop built by test/desktop.sh)
   test/desktop.py DIR/run.sh fuzz N     N random actions
   As a module: T(command, columns, rows)."""
import sys, os, pty, time, select, struct, fcntl, termios, random, signal, warnings
import pyte
from PIL import Image, ImageDraw, ImageFont
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSansMono%s.ttf'
BASE = dict(zip('black red green brown blue magenta cyan white'.split(), '2e3436 cc0000 4e9a06 c4a000 3465a4 75507b 06989a d3d7cf'.split()))
SLOW = float(os.environ.get('SLOW', 1))	# the simulated board needs more time than a computer
def rgb(c, d):
    c = BASE.get(c, c); return d if c == 'default' or len(c) != 6 else tuple(int(c[i:i+2], 16) for i in (0, 2, 4))
def render(scr, out, w=10, cursor=True):
    """The screen as a terminal with square half cells shows it; block characters are drawn, not taken from the font."""
    h = 2*w; im = Image.new('RGB', (scr.columns*w, scr.lines*h)); g = ImageDraw.Draw(im); fonts = [ImageFont.truetype(FONT % b, round(w*1.62)) for b in ('', '-Bold')]
    quad = {0x2596: 4, 0x2597: 8, 0x2598: 1, 0x2599: 13, 0x259a: 9, 0x259b: 7, 0x259c: 11, 0x259d: 2, 0x259e: 6, 0x259f: 14}
    for y in range(scr.lines):
        for x in range(scr.columns):
            c = scr.buffer[y][x]; X, Y = x*w, y*h; fg, bg = rgb(c.fg, (220, 220, 220)), rgb(c.bg, (0, 0, 0)); o = ord(c.data[0]) if c.data else 32
            if c.reverse: fg, bg = bg, fg
            g.rectangle((X, Y, X+w-1, Y+h-1), fill=bg)
            if o == 0x2580: g.rectangle((X, Y, X+w-1, Y+w-1), fill=fg)
            elif 0x2581 <= o <= 0x2588: g.rectangle((X, Y+h-round((o-0x2580)*h/8), X+w-1, Y+h-1), fill=fg)
            elif 0x2589 <= o <= 0x258f: g.rectangle((X, Y, X+round((0x2590-o)*w/8)-1, Y+h-1), fill=fg)
            elif o == 0x2590: g.rectangle((X+w//2, Y, X+w-1, Y+h-1), fill=fg)
            elif o in quad:
                for b in range(4):
                    if quad[o] >> b & 1: g.rectangle((X+(b & 1)*w//2, Y+(b >> 1)*w, X+(b & 1)*w//2+w//2-1, Y+(b >> 1)*w+w-1), fill=fg)
            elif 0x2800 <= o <= 0x28ff:	# braille: dots, as terminals draw them
                for b, (i, j) in enumerate(((0, 0), (0, 1), (0, 2), (1, 0), (1, 1), (1, 2), (0, 3), (1, 3))):
                    if o >> b & 1: r = max(1, w*0.17); X2, Y2 = X + w*(.25+.5*i), Y + h*(.125+.25*j); g.ellipse((X2-r, Y2-r, X2+r, Y2+r), fill=fg)
            elif o != 32: g.text((X, Y), c.data, font=fonts[c.bold], fill=fg)
            if c.underscore: g.line((X, Y+h-2, X+w-1, Y+h-2), fill=fg)
    if cursor and not scr.cursor.hidden: X, Y = scr.cursor.x*w, scr.cursor.y*h; g.rectangle((X, Y, X+1, Y+h-1), fill=(255, 61, 139))
    im.save(out)
class T:
    def __init__(s, cmd, w=100, h=32, env=None):
        s.w, s.h, s.bytes, s.raw = w, h, 0, b''; s.scr = pyte.Screen(w, h); s.st = pyte.ByteStream(s.scr); s.code = None
        s.pid, s.fd = pty.fork()
        if not s.pid:
            os.environ.update(env or {}); time.sleep(.1); os.execvp(cmd[0], cmd)
        s.size(w, h)
    def size(s, w, h): s.w, s.h = w, h; fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', h, w, 0, 0)); s.scr.resize(h, w)
    def wait(s, quiet=.25, most=6):
        """reads until nothing comes for a while; the bytes since the last call"""
        n, end = 0, time.time() + most*SLOW; quiet *= SLOW
        while time.time() < end and select.select([s.fd], [], [], quiet)[0]:
            try: d = os.read(s.fd, 65536)
            except OSError: s.code = 1; break
            if not d: break
            n += len(d); s.raw += d; s.st.feed(d.replace(b'\x1b[?2026h', b'').replace(b'\x1b[?2026l', b''))
        s.bytes += n; return n
    def until(s, text, most=40):
        """waits for a text on the screen; the bytes until then"""
        n, end = s.wait(.3, .5), time.time() + most
        while not s.find(text) and time.time() < end and not s.code: n += s.wait(.3, .5)
        return n + s.wait()
    def key(s, k, quiet=.25):
        os.write(s.fd, k if isinstance(k, bytes) else k.encode()); return s.wait(quiet)
    def _m(s, b, x, y, c='M'): os.write(s.fd, b'\x1b[<%d;%d;%d%s' % (b, x+1, y+1, c.encode()))
    def click(s, x, y, n=1):
        for _ in range(n): s._m(0, x, y); s._m(0, x, y, 'm')
        return s.wait()
    def drag(s, x, y, x2, y2, steps=8):
        s._m(0, x, y); n = s.wait(.05)
        for i in range(1, steps+1): s._m(32, x+(x2-x)*i//steps, y+(y2-y)*i//steps); n += s.wait(.05)
        s._m(0, x2, y2, 'm'); return n + s.wait()
    def wheel(s, x, y, down=1): s._m(64+down, x, y); return s.wait()
    def find(s, t, nth=0):
        """where a text is on the screen"""
        hits = [(l.index(t), y) for y, l in enumerate(s.scr.display) if t in l]; return hits[nth] if len(hits) > nth else None
    def hit(s, t, nth=0, n=1): p = s.find(t, nth); assert p, 'not on the screen: ' + t + '\n' + '\n'.join(s.scr.display); return s.click(p[0]+1, p[1], n)
    def shot(s, out, **k): render(s.scr, out, **k)
    def end(s):
        try: os.kill(s.pid, signal.SIGHUP)
        except OSError: pass
        os.close(s.fd)
        try: os.waitpid(s.pid, 0)
        except OSError: pass
def session(cmd, out=None, w=100, h=32, again=None):
    """what a person does, with checks; prints the bytes each step sent to the terminal; again: makes the command that starts it with options"""
    t = T(cmd, w, h); big = lambda s, f=None: print('%7d bytes  %s' % (f, s), flush=True); ok = []
    def has(s, want=True):	# a slow board gets the time it needs
        end = time.time() + (6*SLOW if SLOW > 1 else 1)
        while (t.find(s) is not None) != want and time.time() < end and not t.code: t.wait(.1, .3)
        return (t.find(s) is not None) == want
    def gone(s): return has(s, False)
    def check(what, v): ok.append(bool(v)); print('  ', 'ok  ' if v else 'FAIL', what, flush=True)
    def title(): return next(((l.index('\u2013'), y) for y, l in enumerate(t.scr.display) if y and '\u2013' in l and '\u00d7' in l), None)
    n = t.until('PicoLinux'); big('the first picture, %d x %d' % (w, h), n); check('bar', has('PicoLinux'))
    n = t.wait(5, 5); big('five seconds of nothing', n)
    big('launcher opens', t.key('\x1bOP')); check('launcher', has('Type a command')); big('launcher closes', t.key('\x1b'))
    big('files opens', t.key('\x1d2')); check('files', has('Everything')); t.hit('Examples'); t.until('blink.lyne'); check('mouse: a place', has('blink.lyne'))
    big('one line further', t.key('\x1b[B')); x, y = title(); n = t.drag(x-20, y, x-8, y+3); big('window moved by 12, 3 in 8 steps', n); check('it moved', title() == (x+12, y+3))
    big('maximised', t.key('\x1b[15~')); check('it fills the screen', title()[1] == 1); big('and back', t.key('\x1b[15~')); check('as before', title() == (x+12, y+3))
    big('minimised', t.key('\x1bOR')); check('gone', gone('Everything')); t.key('\x1d2'); check('back from the dock', has('Everything')); big('closed', t.key('\x1bOS')); check('closed', not title())
    n = t.key('\x1d1', 1.5); big('terminal opens', n); check('shell', has('#')); n = t.key('e', .5); big('one letter typed', n); t.key('cho $((6*7))\r', 1); check('it answers', has('42'))
    n = t.key('seq 200\r', 1.5); big('200 lines run through', n); check('the last ones', has('200')); t.wheel(w//2, h//2, 0); check('the wheel shows older lines', gone('# ')); t.wheel(w//2, h//2, 1)
    t.key('tty; stty size\r', 1); check('a real terminal', has('/dev/')); t.key('sleep 9\r', .5); t.key('\x03', .8); t.key('echo a$((1+1))b\r', .8); check('Ctrl-C stops a program', has('a2b')); t.key('exit\r', 1); check('exit closes the window', not title())
    t.key('\x1bOP'); t.key('echo made by command; sleep 1\r', 1.6); check('a command from the launcher', has('made by command') and has('finished')); t.key('\r')
    t.key('\x1d1', 1.5); t.key('cd /tmp; echo 1 > desk-one; tar czf desk-two.tgz desk-one; exit\r', 1.5); t.key('\x1d2'); t.hit('Temporary'); t.until('desk-one'); t.key('t', 1.5); t.key('touch desk-three; pwd\r', 1); check('a terminal in this folder', has('/tmp')); t.key('exit\r', 1.5); check('Files sees what others have made', has('desk-three')); t.hit('desk-two.tgz', n=2); check('what is in an archive', has('(END)') and has('desk-one')); t.key('q', 1); t.key('\r'); t.key('\x1bOS')
    t.key('\x1d1', 1.5); t.key('rm /tmp/desk-*; exit\r', 1.5)
    t.key('\x1d3'); t.key('one\rtwo'); check('the editor', has('two')); t.key('\x13'); t.key('\x15'); t.key('desk-test.txt\r'); check('saved', has('Saved') and has('desk-test.txt')); t.key('\x1bOS')
    t.key('\x1d1', 1.5); t.key('cat /root/desk-test.txt; rm /root/desk-test.txt\r', 1); check('what was saved', has('one') and has('two')); t.key('exit\r', 1)
    t.key('\x1d7'); t.until('EXAMPLES'); t.key('\x0e'); t.key('a = 1\r\rprint tepm()'); t.key('\x13'); t.key('desk-test.lyne\r'); t.key('\x1b[15~'); t.until('ended'); check('CodeLyne: the line of an error', has('there is no function') and has('error: there is'))
    t.key('\x1b[F' + 6*'\x7f' + '6*7'); t.key('\x1b[D'*0); t.key('\x1b[15~'); t.until('ended'); print(t.find('42'), t.find('error')) if gone('42') else None; check('repaired, it runs', has('42')); t.key('\x1b'); t.key('\x1bOS'); t.key('\x1d1', 1.5); t.key('rm /root/desk-test.lyne; exit\r', 1)
    # writing: names, undo, find and replace, definitions, whole lines
    t.key('\x1d7'); t.until('EXAMPLES'); t.key('\x0e'); check('an empty file tells the keys', has('completes a name')); t.key('def twice(w, h=1):\rreturn w * h\r'); t.key('\x1b[Z'); t.key('import bme280\rtw\t'); t.key('3)\ranal\t'); check('Tab completes a name of the file and one of PicoLyne', has('twice(3)') and has('analog('))
    t.key('26)\rbme280.'); t.key('\t'); check('names of a module, with their brackets', has('start(at=0x76)')); t.key('re\t'); check('typing goes on choosing', has('bme280.read()')); t.key('\rt'); t.key('\t'); t.key('\x1b[B' * 2); t.key('\x1b'); t.key('\x7f')
    t.key('\x06twice'); t.key('\tdouble'); t.key('\x01'); check('find and replace', has('double(3)') and has('def double(w') and gone('twice(')); t.key('\x1b'); t.key('\x1a'); check('undo takes all of it back', has('twice(3)') and has('def twice(w')); t.key('\x19'); check('redo brings it again', has('double(3)') and has('def double(w') and gone('twice(')); t.key('\x1a'); check('and undo', has('twice(3)') and has('def twice(w') and gone('double'))
    t.key('\x0c4\r'); t.key('\x1b[C'); t.key('\x04'); check('to a definition', has('Line 1, column 10')); t.key('\x1f'); check('a comment', has('# def twice')); t.key('\x1f'); check('and none', has('def twice') and gone('# def twice'))
    t.key('\x0c5\r'); t.key('\x1b[F'); t.key('\x1b[D' * 5); t.key('\x04'); [t.key('\x0c%d\r' % i) for i in (6,)]; t.key('\x1b[C' * 9); t.key('\x04', .5); check('into a module', has('bme280.lyne -')); t.key('\x17'); t.key('\x17'); t.key('\x17'); t.key('\x1bOS'); t.key('\x1bOS')
    # the launcher by name, copying between a terminal and the editor, stopping a program
    t.key('\x1bOP'); t.key('moni'); t.key('\r'); check('the launcher finds a program by its name', has('Processor')); t.key('\x1bOS')
    t.key('\x1d1', 1.5); t.key('echo copy-$((40+2))-me; sleep 77 &\r', 1.2); p = t.find('copy-42-me'); t.drag(p[0], p[1], p[0]+9, p[1]); check('the mouse copies in a terminal', has('Copied.')); t.key('echo x'); t.key('\x1dv', .8); check('and it is pasted into one', has('echo xcopy-42-me')); t.key('\x03', .8)
    t.key('\x1d3'); t.key('\x16'); check('and into the editor', has('1  copy-42-me')); t.key('\x1bOS'); t.key('\x1bOS')
    t.key('\x1d4'); t.until('sleep', 8)
    if has('sleep'):	# on a computer all programs are called qemu-arm
        t.hit('sleep'); t.key('s'); check('Stop asks first', has('Stop sleep?')); t.key('s'); t.wait(4.5, 4.5); check('the program is stopped', has('told to stop') or gone('sleep')); t.wait(4, 4); check('and gone', gone('sleep'))
    t.key('\x1bOS'); t.key('exit\r', 1)
    if has('Terminal'): t.key('exit\r', 1)	# it said that something still runs
    # files
    t.key('\x1d2'); check('how much room there is', has('KB free here')); t.hit('Temporary'); t.key('f'); t.key('desk-box\r'); check('a new folder', has('desk-box')); t.key('n'); t.key('desk-a.txt\r', .5); t.key('hello\x13'); t.key('\x1bOS'); check('a new file', has('desk-a.txt')); t.key('c'); t.key('v', .8); check('a copy beside it', has('desk-a-2.txt'))
    t.hit('desk-a-2.txt'); t.key('x'); t.hit('desk-box'); t.key('\r'); t.key('v', .8); check('moved into the folder', has('/tmp/desk-box') and has('desk-a-2.txt')); t.key('\x7f'); check('it is gone here', gone('desk-a-2.txt')); t.hit('desk-a.txt'); t.key('r'); t.key('\x15desk-b.txt\r'); check('another name', has('desk-b.txt') and gone('desk-a.txt'))
    t.key('dd'); check('deleted', gone('desk-b.txt')); t.hit('desk-box'); t.key('dd'); check('a folder that is not empty asks once more', has('not empty') and has('desk-box')); t.key('d', .8); check('then it goes, too', not [1 for y in t.scr.display if '  desk-box ' in y]); t.key('\x1bOS')
    # plot
    big('plot opens', t.key('\x1d0')); check('the temperature', has('Temperature') and has(' from ')); t.key('c'); t.key('for i in $(seq 60); do echo $((i*i%50)), $i; done\r'); t.until('(ended)'); check('the numbers of a command, two lines', has('60 numbers') and has('from 1 to 60')); t.key('c'); t.key('\x15echo no\r'); t.until('(ended)'); t.wait(1); check('a command without numbers', has('no numbers')); t.key('\x1bOS')
    big('monitor opens', t.key('\x1d4')); n = t.wait(3, 3.2); big('three seconds of the monitor', n); check('monitor', has('Temperature')); t.key('\x1bOS')
    t.key('\x1d5'); check('pins', has('GP15')); p = t.find('21 20 19'); t.click(p[0], p[1]); check('mouse: a pin, and what it can do', has('GP21') and has('number 27') and has('I2C0 SCL')); t.key('\x1bOS')
    t.key('\x1d9', 1); t.until('Wikipedia'); check('WebLyne in a window', has('Wikipedia') and has('WebLyne: WebLyne')); p = t.find('Raspberry Pi micro'); t.key('g'); t.key('/usr/share/examples/page.sh\r', 1.5); check('it opens a file', has('#!/bin/sh')); t.key('b', 1.5); t.until('Wikipedia'); t.wheel(w//2, h//2); t.hit('for words to'); t.key('h', 1.5); t.until('Keys'); check('its help', has('Shift-Tab')); t.click(*[(l.index('WebLyne  Help')+2, y) for y, l in enumerate(t.scr.display) if 'WebLyne  Help' in l][0]); t.until('Wikipedia'); check('the mouse reaches the program in the window', has('Wikipedia')); t.key('q', 1.5); check('q closes the window', gone('Wikipedia'))
    t.key('\x1d8'); big('light theme', t.key('l')); t.key('d'); t.key('\x1bOS')
    for i in (4, 2, 3): t.key('\x1d%d' % i)
    big('three windows side by side', t.key('\x1da')); big('next window', t.key('\x1bOQ')); t.size(80, 24); t.wait(1.5); check('another size', has('PicoLinux')); t.size(w, h); t.wait(1.5)
    if out: t.shot(out)
    t.raw = b''; t.key('\x1b[21~', 1.5); e = t.raw; check('leaves the terminal as it was', all(c in e for c in (b'\x1b[?1006l', b'\x1b[?1002l', b'\x1b[?2004l', b'\x1b[?25h', b'\x1b[?1049l')))
    if again: t.end(); t = T(again('desktop -l -w 2'), w, h); t.until('PicoLinux'); t.key('\x1d8'); check('light, by an option', has('\u25cb')); t.key('w'); t.key('\x1b[21~', 1.5); t.end(); t = T(again('desktop'), w, h); t.until('PicoLinux'); check('the choice is kept', has('\u25cb')); t.key('\x1b[20~'); t.key('\x1b[21~', 1.5); t.end(); t = T(again('desktop -w 0'), w, h); t.until('PicoLinux'); check('dark again', gone('\u25cb')); t.key('\x1b[21~', 1.5)
    return t, ok
def fuzz(cmd, n, seed=1, w=100, h=32):
    """random keys, mouse and sizes: the desktop has to live, and to leave in order"""
    r = random.Random(seed); t = T(cmd, w, h); t.until('PicoLinux'); names = [b'\x1d%d' % i for i in range(10)]
    for i in range(n):
        k = r.random()
        if k < .3: t._m(r.choice([0, 0, 32, 32, 64, 65, 2, 35]), r.randrange(w), r.randrange(h), r.choice('MMm'))
        elif k < .4: x, y = r.randrange(w), r.randrange(h); t._m(0, x, y); [t._m(32, r.randrange(w), r.randrange(h)) for _ in range(5)]; t._m(0, x, y, 'm')
        elif k < .55: os.write(t.fd, r.choice(names))
        elif k < .7: os.write(t.fd, r.choice([b'\x1b[A', b'\x1b[B', b'\x1b[C', b'\x1b[D', b'\r', b'\x1b', b'\x7f', b'\t', b'\x1b[5~', b'\x1b[6~', b'\x1b[H', b'\x1b[F', b'\x1b[Z', b'\x1b[1;2C', b'\x1b[1;5D', b'\x1b[3~']))
        elif k < .8: os.write(t.fd, r.choice([b'\x1bOP', b'\x1bOQ', b'\x1bOR', b'\x1bOS', b'\x1b[15~', b'\x1b[17~', b'\x1b[18~', b'\x1b[20~', b'\x1da', b'\x1dr']))
        elif k < .88: os.write(t.fd, r.choice([b'\x06', b'\x07', b'\x04', b'\x1a', b'\x1a', b'\x19', b'\x1dv', b'\x0c', b'\x1f', b'\x01', b'\x03', b'\x16', b'\x18', b'\x0e', b'\x17', b'\x10', b'\x00', b'\x13']))
        elif k < .97: os.write(t.fd, bytes(r.choice(b'abcxyz 01[]{};"\'#\xc3\xa9\xe2\x82\xac\xcc\x81\xc2\x9b\xe4') for _ in range(r.randrange(1, 9))))
        else: w, h = r.randrange(20, 210), r.randrange(5, 70); t.size(w, h)
        if i % 5 == 0: t.wait(.01, .5)
        if t.code: return print('FAIL: ended after', i, 'seed', seed, os.waitpid(t.pid, 0)[1], [l.strip() for l in t.scr.display if 'signal' in l]) or t
    t.size(100, 32); t.wait(1.5); os.write(t.fd, b'\x1b\x1b'); t.wait(.3); t.raw = b''
    for _ in range(20):
        if b'\x1b[?1049l' in t.raw or t.code: break
        os.write(t.fd, b'\x1b\x1b[21~'); t.wait(.8)
    print('seed', seed, n, 'actions,', t.bytes, 'bytes:', 'leaves in order' if b'\x1b[?1049l' in t.raw else 'FAIL: did not leave'); return t
if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) > 2 and a[1] == 'fuzz':
        for s in range(int(a[3]) if len(a) > 3 else 1, (int(a[4]) if len(a) > 4 else 1) + 1): t = fuzz([a[0], '-c', 'desktop'], int(a[2]), s); t.end()
    else: t, ok = session([a[0], '-c', 'desktop'], *a[1:2], again=lambda c: [a[0], '-c', c]); t.end(); print(sum(ok), 'of', len(ok), 'checks'); sys.exit(sum(ok) < len(ok))
