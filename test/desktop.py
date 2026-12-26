"""Drives the desktop in an emulated terminal: keys, mouse, pictures of the screen, and how many bytes each action costs.
   test/desktop.py DIR/run.sh            scripted session (DIR from test/pc.sh, with /bin/desktop built by test/desktop.sh)
   test/desktop.py DIR/run.sh fuzz N     N random actions
   As a module: T(command, columns, rows)."""
import sys, os, pty, time, select, struct, fcntl, termios, random, signal, warnings
import pyte
from PIL import Image, ImageDraw, ImageFont
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSansMono%s.ttf'
BASE = dict(zip('black red green brown blue magenta cyan white'.split(), '2e3436 cc0000 4e9a06 c4a000 3465a4 75507b 06989a d3d7cf'.split()))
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
        n, end = 0, time.time() + most
        while time.time() < end and select.select([s.fd], [], [], quiet)[0]:
            try: d = os.read(s.fd, 65536)
            except OSError: s.code = 1; break
            if not d: break
            n += len(d); s.raw += d; s.st.feed(d.replace(b'\x1b[?2026h', b'').replace(b'\x1b[?2026l', b''))
        s.bytes += n; return n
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
