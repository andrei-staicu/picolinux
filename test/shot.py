"""Renders captured console bytes to a PNG, as a terminal would show them."""
import sys, pyte
from PIL import Image, ImageDraw, ImageFont
src, out, cols, rows = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
start = sys.argv[5].encode() if len(sys.argv) > 5 else None
d = open(src, 'rb').read()
if start: d = d[d.index(start):]
d = d.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
scr = pyte.Screen(cols, rows); pyte.ByteStream(scr).feed(d)
F = [f for f in ('/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf',)][0]
S = 15; font = ImageFont.truetype(F, S); w = round(font.getlength('M')); h = 2 * w
last = max(y for y in range(rows) if any(scr.buffer[y][x].data != ' ' or scr.buffer[y][x].bg != 'default' for x in range(cols))) + 1
P = 18; im = Image.new('RGB', (cols*w + 2*P, last*h + 2*P), (13, 17, 23)); g = ImageDraw.Draw(im)
N = {'default': None, 'green': '3fb950', 'blue': '79b8ff', 'cyan': '56d4dd', 'red': 'ff7b72', 'brown': 'd29922', 'yellow': 'd29922', 'magenta': 'bc8cff', 'white': 'c9d1d9', 'black': '484f58'}
def col(c, d): 
    c = N.get(c.replace('bright', ''), c); return d if c is None else tuple(int(c[i:i+2], 16) for i in (0, 2, 4))
for y in range(last):
    for x in range(cols):
        c = scr.buffer[y][x]; X, Y = P + x*w, P + y*h; fg, bg = col(c.fg, (214, 222, 230)), col(c.bg, (13, 17, 23))
        if c.reverse: fg, bg = bg, fg; g.rectangle((X, Y, X+w-1, Y+h-1), fill=bg)
        elif bg != (13, 17, 23): g.rectangle((X, Y, X+w-1, Y+h-1), fill=bg)
        if c.data in '█▄' : g.rectangle((X, Y if c.data == '█' else Y+w, X+w-1, Y+h-1), fill=fg)
        elif c.data == '▀' and c.bg == 'default': g.rectangle((X, Y, X+w-1, Y+w-1), fill=fg)
        elif c.data == '▀':
            g.rectangle((X, Y, X+w-1, Y+w-1), fill=fg); g.rectangle((X, Y+w, X+w-1, Y+h-1), fill=bg)
        elif c.data != ' ': g.text((X, Y), c.data, font=font, fill=fg)
im.save(out); print(out, im.size)
