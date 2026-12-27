#!/usr/bin/env python3
"""Draws the icons of the desktop and turns them into characters: every cell gets the block character and the two colours
that come closest to the drawing. Only characters of U+2580..259F, which terminals draw themselves or have in every font.
   tools/icons.py user/desk/icons.h [SHEET.png]"""
import sys, math
import numpy as np
from PIL import Image, ImageDraw
N = 512
def grad(a, b, r=.23, edge=None):
    """a plate with round corners, light above"""
    im = Image.new('RGBA', (N, N)); y = np.linspace(0, 1, N)[:, None, None]; c = np.array(a)*(1-y) + np.array(b)*y; px = np.broadcast_to(c, (N, N, 3)).astype('uint8')
    m = Image.new('L', (N, N)); ImageDraw.Draw(m).rounded_rectangle((0, 0, N-1, N-1), int(N*r), fill=255); im.paste(Image.fromarray(px), (0, 0), m); return im
def hx(s): return tuple(int(s[i:i+2], 16) for i in (0, 2, 4))
def P(*v): return [tuple(int(c*N) for c in p) for p in v]
W = (255, 255, 255)
def line(d, pts, w, c):
    p = P(*pts); w = int(w*N); d.line(p, fill=c, width=w, joint='curve'); [d.ellipse((x-w//2, y-w//2, x+w//2, y+w//2), fill=c) for x, y in p]
def box(d, x0, y0, x1, y1, c, r=0): d.rounded_rectangle([int(v*N) for v in (x0, y0, x1, y1)], int(r*N), fill=c)
def disc(d, x, y, r, c): d.ellipse([int(v*N) for v in (x-r, y-r, x+r, y+r)], fill=c)
PLATE = {'term': ('67606c', '262026'), 'files': ('ffb03a', 'e07800'), 'edit': ('ffffff', 'e6cdd8'), 'mon': ('86c0ff', '3f7df0'), 'pins': ('5fe39c', '1f9c58'), 'pics': ('c88cff', '7a46d8'), 'code': ('ff6aa8', 'b3124f'), 'set': ('b3a2ac', '6a5763'), 'web': ('5fd7d7', '1f7f9f'), 'plot': ('5a6ea8', '232f57')}
NAMES = list(PLATE)
def art(n, style, small=False):
    a, b = map(hx, PLATE[n]); plate = style != 'objects'; im = grad(a, b) if plate else Image.new('RGBA', (N, N)); d = ImageDraw.Draw(im); s = small
    if n == 'term':
        if not plate: box(d, .02, .1, .98, .9, hx('3a2030'), .1); box(d, .02, .1, .98, .25, hx('ff3d8b'), .1)
        if s: line(d, [(.2, .22), (.46, .5), (.2, .78)], .17, hx('ff9cc6')); box(d, .55, .75, .9, .9, W)
        else: line(d, [(.22, .3), (.43, .5), (.22, .7)], .11, hx('ff8cbc')); box(d, .52, .68, .82, .765, W)
    elif n == 'files':
        back, face = (hx('fff3d6'), W) if plate else (hx('e08c00'), hx('ffc850'))
        if s: box(d, .13, .25, .5, .6, back); box(d, .13, .5, .87, .87, face)
        else: box(d, .19, .25, .5, .5, back, .04); box(d, .19, .31, .81, .6, back, .04); box(d, .19, .44, .81, .75, face, .04); d.rectangle([int(v*N) for v in (.19, .425, .81, .445)], fill=hx('f7b233') if plate else hx('b36b00'))
    elif n == 'edit':
        if not plate: box(d, .15, .02, .85, .98, W, .06)
        if s: box(d, .25, .25, .75, .38, hx('b3124f')); box(d, .25, .62, .62, .75, hx('c9a7b7'))
        else:
            for y, e, c in ((.25, .75, 'b3124f'), (.4375, .62, 'cfaabb'), (.625, .5, 'cfaabb')): box(d, .25, y, e, y+.0625, hx(c))
            line(d, [(.8, .44), (.62, .74)], .11, hx('ff3d8b')); d.polygon(P((.55, .72), (.67, .79), (.55, .86)), fill=hx('4a1230'))
    elif n == 'mon':
        if not plate: box(d, .02, .12, .98, .88, hx('24304f'), .08)
        if s: [box(d, x, y, x+.18, .87, W) for x, y in ((.13, .5), (.41, .13), (.69, .38))]
        else: [box(d, x, y, x+.125, .8125, c) for x, y, c in ((.125, .56, hx('d8e8ff')), (.3125, .375, W), (.5, .5, hx('d8e8ff')), (.6875, .1875, W))]
    elif n == 'pins':
        if s: box(d, .25, .25, .75, .75, hx('10291b')); [box(d, x, y, x+.12, y+.14, W) for x in (.05, .83) for y in (.25, .6)]
        else:
            for y in (.25, .4375, .625): box(d, .12, y, .88, y+.085, hx('ffe9a8') if plate else hx('ffb12b'))
            box(d, .25, .1875, .75, .8125, hx('12301f'), .03); box(d, .3125, .25, .42, .36, hx('5fe39c'))
    elif n == 'pics':
        if not plate: box(d, .02, .12, .98, .88, W, .05); box(d, .08, .2, .92, .8, hx('a8c5ff'))
        disc(d, .7, .3, .1 if not s else .15, hx('ffe08a'))
        if s: d.polygon(P((0.05, .9), (.4, .35), (.72, .9)), fill=W)
        else: d.polygon(P((.14, .8), (.4, .36), (.66, .8)), fill=W); d.polygon(P((.5, .8), (.68, .55), (.87, .8)), fill=hx('dcc2ff') if plate else hx('ff8cbc'))
    elif n == 'code':
        if not plate: disc(d, .5, .55, .42, hx('d61f64')); d.polygon(P((.5, .2), (.2, .02), (.55, .02)), fill=hx('3ddc84'))
        if s: line(d, [(.38, .22), (.14, .5), (.38, .78)], .14, W); line(d, [(.62, .22), (.86, .5), (.62, .78)], .14, W)
        else: line(d, [(.31, .32), (.15, .5), (.31, .68)], .085, W); line(d, [(.69, .32), (.85, .5), (.69, .68)], .085, W); line(d, [(.58, .24), (.42, .76)], .085, hx('8dffc0'))
    elif n == 'set':
        c = W if plate else hx('8c7a86')
        if s: disc(d, .5, .5, .36, c); disc(d, .5, .5, .15, b)
        else:
            for i in range(8): t = i*math.pi/4; line(d, [(.5, .5), (.5+.31*math.cos(t), .5+.31*math.sin(t))], .13, c)
            disc(d, .5, .5, .255, c); disc(d, .5, .5, .11, hx('6f5c68'))
    return im
def masks():
    """the characters as 8 by 8 maps: which part has the first colour"""
    y, x = np.mgrid[0:8, 0:8]; m = {0x20: np.zeros((8, 8), bool), 0x2580: y < 4, 0x2590: x > 3, 0x2588: np.ones((8, 8), bool)}
    for i in range(1, 8): m[0x2580+i] = y >= 8-i
    for i in range(1, 8): m[0x2590-i] = x < i
    for ch, q in {0x2596: 4, 0x2597: 8, 0x2598: 1, 0x2599: 13, 0x259a: 9, 0x259b: 7, 0x259c: 11, 0x259d: 2, 0x259e: 6, 0x259f: 14}.items(): m[ch] = ((q >> ((x > 3) + 2*(y > 3))) & 1).astype(bool)
    return m
M = masks(); LV = [0, 95, 135, 175, 215, 255]; X = np.array([(LV[a], LV[b], LV[c]) for a in range(6) for b in range(6) for c in range(6)] + [(8+10*i,)*3 for i in range(24)], float)
def near(c): r = (c[0]+X[:, 0])/2/256; d = c-X; return int(np.argmin((2+r)*d[:, 0]**2 + 4*d[:, 1]**2 + (3-r)*d[:, 2]**2))
def cells(im, w, h, pixel=False):
    """[(character, colour, colour behind)], colours -1 where the desktop shows through"""
    k = 8; a = np.asarray(im.resize((w*k, h*k), Image.BOX), float); out = []
    for cy in range(h):
        for cx in range(w):
            t = a[cy*k:cy*k+k, cx*k:cx*k+k]; al = t[:, :, 3] > 127; c = t[:, :, :3]; best = None
            for ch, m in M.items():
                if pixel and ch not in (0x20, 0x2580): continue
                e = 0; col = []
                for part in (m, ~m):
                    n = part.sum()
                    if not n: col.append(None); continue
                    o = al & part
                    if o.sum()*2 < n: col.append(-1); e += o.sum()*60000; continue
                    v = c[o].mean(0); col.append(v); e += ((c[o]-v)**2).sum() + (n-o.sum())*60000
                if best is None or e < best[0]-1: best = (e, ch, col)
            out.append((best[1], best[2][0], best[2][1]))
    return out
INK = {'w': 'ffffff', 'p': 'ff8cbc', 'c': 'ffe08a', 'r': 'c81e5e', 'g': 'c3a0b0', 'k': 'ff3d8b', 'd': '14301f', 'y': 'ffe08a', 'l': 'd2e6ff', 'v': 'dcc2ff', 'm': '9dffc8', 't': '5a1237'}
BIG = {	# half a cell for each letter, 16 by 8; at most two colours in a cell, the plate is one
'term': """|||...ppp.........|.....ppp........|.....ppp........|...ppp..wwwww...|""", 'files': """||..ccccc.........|..cccccccccccc..|..cccccccccccc..|..wwwwwwwwwwww..|..wwwwwwwwwwww..|..wwwwwwwwwwww..|""",
'edit': """||............kk..|..rrrrrrr...kk..|...........kk...|..gggggg..kk....|.........kk.....|..ggg...tt......|""", 'mon': """||...........ww...|...........ww...|.......ww..ww...|.......ww..ww...|...ll..ww..ww...|...ll..ww..ww...|""",
'pins': """||....dddddddd....|..yyddmmddddyy..|....dddddddd....|....dddddddd....|..yyddddddddyy..|....dddddddd....|""", 'pics': """||..........yyy...|.....ww...yyy...|....wwww........|...wwwwww.vv....|..wwwwwwwwvvvv..|..wwwwwwwwvvvv..|""",
'code': """||..wwwwwww.......||....mmmmmmmm....||....yyyyy.......||""", 'set': """||...ww.wwww.ww...|....wwwwwwww....|..wwww....wwww..|..wwww....wwww..|....wwwwwwww....|...ww.wwww.ww...|""", 'web': """||.....wwwwww.....|...ww..ww..ww...|...wwwwwwwwww...|...wwwwwwwwww...|...ww..ww..ww...|.....wwwwww.....|""",
'plot': """||...........pp...|...pp.....pp....|..pppp...pp.....|..pp.pp.pp......|......ppp.......|..wwwwwwwwwwww..|"""}
SMALL = {'term': '|.pp.....|...pp...|.pp.www.|........', 'files': '|.ccc....|.cccccc.|.wwwwww.|.wwwwww.', 'edit': '|........|.rrrrrr.|........|.gggg...', 'mon': '|.....w..|...w.w..|.w.w.w..|.w.w.w..', 'pins': '|yyddddyy|..dddd..|yyddddyy|..dddd..', 'pics': '|.....yy.|..ww....|.wwww...|wwwwwwww', 'code': '|.wwww...|........|..mmmmm.|........', 'set': '|..wwww..|.ww..ww.|.ww..ww.|..wwww..', 'web': '|..wwww..|.w.ww.w.|.wwwwww.|..wwww..', 'plot': '|......pp|.pp..pp.|pp.ppp..|........'}
QUAD = {0: 0x20, 1: 0x2598, 2: 0x259d, 3: 0x2580, 4: 0x2596, 5: 0x258c, 6: 0x259e, 7: 0x259b, 8: 0x2597, 9: 0x259a, 10: 0x2590, 11: 0x259c, 12: 0x2584, 13: 0x2599, 14: 0x259f, 15: 0x2588}
def drawn(n, small=False):
    """a plate with a gradient and round corners, and a symbol from letters above"""
    w, h = (4, 2) if small else (8, 4); rows = (SMALL if small else BIG)[n].split('|')[1:]; rows = [(r + '.'*(2*w))[:2*w] for r in (rows + ['']*(2*h))[:2*h]]; a, b = (np.array(hx(c), float) for c in PLATE[n]); cut = [] if small else [2]; out = []
    for y, k in enumerate(cut):
        for q in (y, 2*h-1-y): rows[q] = ' '*k + rows[q][k:2*w-k] + ' '*k
    tone = lambda y: a + (b-a)*((y+.5)/(2*h))
    for cy in range(h):
        for cx in range(w):
            q = [rows[2*cy+j][2*cx+i] for j in (0, 1) for i in (0, 1)]; q = ['.' if c == ' ' else c for c in q] if len(set(q)) > 2 else q; kinds = sorted(set(q), key=lambda c: (c == ' ', c == '.')); assert len(kinds) < 3, (n, cx, cy, q)
            if kinds == ['.']: out.append((0x2580, tone(2*cy), tone(2*cy+1))); continue
            f = lambda c: -1 if c == ' ' else tone(2*cy+.5) if c == '.' else np.array(hx(INK[c]), float)
            if len(kinds) == 1: out.append((0x20, None, f(kinds[0]))); continue
            out.append((QUAD[sum(1 << i for i in range(4) if q[i] == kinds[0])], f(kinds[0]), f(kinds[1])))
    return out
def paint(cs, w, h, bg, s, deep=False):
    im = Image.new('RGB', (w*s, h*2*s), bg); d = np.asarray(im).copy(); q = lambda c: np.array(bg) if c is None or np.isscalar(c) else np.array(c) if deep else X[near(np.array(c, float))]
    for i, (ch, f, b) in enumerate(cs):
        m = np.asarray(Image.fromarray((M[ch]*255).astype('uint8')).resize((s, 2*s), Image.NEAREST)) > 0; t = np.empty((2*s, s, 3)); t[m] = q(f); t[~m] = q(b); y, x = i//w*2*s, i % w*s; d[y:y+2*s, x:x+s] = t
    return Image.fromarray(d.astype('uint8'))
def sheet(out):
    D = [('A: pixels, 8 x 8 half blocks', 'plates', True, 8, 4, False), ('B: plates with a symbol, drawn for quarter cells (chosen)', 'drawn', False, 8, 4, False), ('C: objects without a plate', 'objects', False, 8, 4, False), ('B small, for 80 x 24', 'drawn', False, 4, 2, True)]
    from PIL import ImageFont
    f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 17); im = Image.new('RGB', (1500, 1290), (245, 245, 245)); g = ImageDraw.Draw(im); y = 10
    for name, st, px, w, h, sm in D:
        g.text((14, y), name + ', 256 colours; at the right at the size of a terminal, dark, light, and in all colours', font=f, fill=0); y += 28
        for j, (bg, deep) in enumerate((((58, 58, 58), False), ((255, 215, 215), False), ((58, 33, 48), True))):
            z = 11 if h == 4 else 18
            if j < 2: g.rectangle((10, y+j*130, 1090, y+j*130+122), fill=bg)
            g.rectangle((1110, y+j*88, 1490, y+j*88+80), fill=bg)
            for i, n in enumerate(NAMES):
                cs = drawn(n, sm) if st == 'drawn' else cells(art(n, st, sm), w, h, px)
                if j < 2: p = paint(cs, w, h, bg, z, deep); im.paste(p, (24+i*133, y+j*130+(122-p.height)//2))
                p = paint(cs, w, h, bg, 5 if h == 4 else 8, deep); im.paste(p, (1118+i*46, y+j*88+(80-p.height)//2))
        y += 285
    im.save(out)
def header(out):
    tones = {}; big, small = [], []
    def tone(c):
        if c is None: return 0
        if np.isscalar(c): return 255
        i = near(np.array(c, float)); tones.setdefault(i, []).append(c); return 1000+i
    for lst, w, h, sm in ((big, 8, 4, False), (small, 4, 2, True)):
        for n in NAMES: lst.append([(ch - 0x2580 if ch != 32 else 63, tone(f), tone(b)) for ch, f, b in drawn(n, sm)])
    use = sorted(tones, key=lambda t: -len(tones[t]))[:62]; to = {t: t if t in use else min(use, key=lambda u: ((X[u]-X[t])**2).sum()) for t in tones}	# the rarest go to their neighbours
    places = {t: 192+k for k, t in enumerate(sorted(use))}; ix = {t: places[to[t]] for t in tones}; tones = {t: tones[t] for t in use}; fix = lambda v: ix[v-1000] if v >= 1000 else 192 if v == 0 else 255
    with open(out, 'w') as f:
        f.write('/* made by tools/icons.py: character (U+2580 + n, 63: blank), colour, colour behind; 255: what is there stays */\n#define TONES %d\nstatic const struct tone icon_tones[TONES] = {' % len(places))
        f.write(','.join(' { 0x%02x%02x%02x, %d }' % (*np.mean(tones[t], 0).round().astype(int), t+16) for t in sorted(tones)) + ' };\n')
        for nm, l, n in (('icon_big', big, 32), ('icon_small', small, 8)): f.write('const u8 %s[NAPPS][%d][3] = {\n' % (nm, n) + ',\n'.join('\t{ ' + ', '.join('{ %d, %d, %d }' % (ch, fix(a), fix(b)) for ch, a, b in q) + ' }' for q in l) + ' };\n')
    print(len(places), 'tones')
if __name__ == '__main__':
    header(sys.argv[1])
    if len(sys.argv) > 2: sheet(sys.argv[2])
