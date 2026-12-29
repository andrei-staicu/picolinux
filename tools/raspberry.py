#!/usr/bin/env python3
"""Draws the wallpaper of the desktop: a raspberry with one drupelet that jumps out of it. Our own drawing, made of balls and leaves.
   tools/raspberry.py            writes user/desk/raspberry.h, in two sizes, three bits a pixel
   tools/raspberry.py OUT.png    a picture of it on the dark and the light background"""
import sys, math
from PIL import Image, ImageDraw
# 0 nothing, 1 a gleam, 2 light, 3 the fruit, 4 dark, 5 between the drupelets, 6 leaf, 7 leaf in the shadow
TONE = [None, 'ffb3d1', 'ff3d8b', 'cc1c5e', '970f43', '6e0a31', '3ddc84', '24945a']
def ball(p, cx, cy, r, side=0.0):
    """one drupelet: light comes from the upper left; side: how far it is turned away from us, None: only its dark rim"""
    for y in range(int(cy-r-1), int(cy+r+2)):
        for x in range(int(cx-r-1), int(cx+r+2)):
            dx, dy = (x+.5-cx)/r, (y+.5-cy)/r; d = dx*dx + dy*dy
            if d > 1: continue
            if side is None: p[x, y] = 5; continue
            l = -.55*dx - .62*dy + .56*math.sqrt(1-d) - side
            p[x, y] = 2 if l > .62 else 3 if l > .22 else 4
    if side is None: return
    g = max(1, round(r*.34)); gx, gy = round(cx-r*.42), round(cy-r*.46)
    if side < .3:
        for i in range(g):
            for j in range(g): p[gx+i, gy+j] = 1
def leaf(d, x, y, a, n, wd, c):
    """a pointed leaf of the length n, which bends down at its end"""
    l, r = [], []
    for i in range(13):
        t = i/12; w = wd*math.sin(math.pi*min(1, t*.86+.14))**.8*(1-t*.25); px, py = x+math.cos(a)*n*t, y+math.sin(a)*n*t+n*.30*t*t
        l.append((px-math.sin(a)*w, py+math.cos(a)*w)); r.append((px+math.sin(a)*w, py-math.cos(a)*w))
    d.polygon(l+r[::-1], fill=c)
def draw(h):
    """the whole of it, h pixels high"""
    u = h/40; W, H = round(48*u), h; im = Image.new('P', (W, H)); p = im.load(); cx, top, bw, bh = 19.5*u, 9.5*u, 14.5*u, 30*u; r = 3.35*u
    def half(y):	# the outline: broad shoulders, a blunt tip
        t = (y-top)/bh; return 0 if not 0 <= t <= 1 else bw*(1-max(0, (.30-t)/.30)**2.2*.42)*math.sqrt(max(0, 1-max(0, (t-.30)/.72)**2.1))
    balls = []
    for row, n in enumerate((4, 5, 4, 5, 4, 3, 2)):	# like bricks, narrower towards the tip
        y = top+r*.8+row*4.05*u; w = (0, 0, 0, .58, .86, 1)[n]*13.2*u*(1 if row < 4 else .93) if n > 2 else 3.3*u
        for i in range(n): q = 2*i/(n-1)-1; balls.append((cx+w*math.sin(q*1.2)/math.sin(1.2), y+(1-q*q)*r*.40, r*(1.04-.10*abs(q)), .30*max(0, q)**2+.10*max(0, row/6-.55)))
    for y in range(h):
        for x in range(W):
            if abs(x+.5-cx) < half(y+.5)-r*.45: p[x, y] = 5
    gone = max((b for b in balls if b[1] < top+bh*.42), key=lambda b: b[0]*1.2-b[1])	# the one that has left: its place is dark
    for b in sorted(balls, key=lambda b: (b[1], -abs(b[0]-cx))):
        if b is gone: ImageDraw.Draw(im).ellipse((b[0]-b[2], b[1]-b[2], b[0]+b[2]-1, b[1]+b[2]-1), fill=5)
        else: ball(p, b[0], b[1], b[2]+.75, None); ball(p, *b)
    d = ImageDraw.Draw(im); y = top+1.2*u
    for a, n, c in ((-.30, 11, 7), (math.pi+.30, 11, 7), (.42, 10, 6), (math.pi-.42, 10, 6), (math.pi/2-.1, 6, 7)): leaf(d, cx, y, a, n*u, 2.0*u, c)
    s = [(cx+math.sin(i/8*1.2)*4.2*u, y-i/8*9.5*u) for i in range(9)]; d.line(s, fill=7, width=round(2.4*u)); d.line([(a-u*.5, b) for a, b in s], fill=6, width=max(1, round(u)))
    x, y = 42.4*u, 6.6*u; ball(p, x, y, r*1.2)
    for i, a in enumerate((2.0, 2.45, 2.9)):	# where it comes from
        for k in range(round(2*u)+(i == 1)): p[int(x+math.cos(a)*(r*1.2+1.9*u+k)), int(y+math.sin(a)*(r*1.2+1.9*u+k))] = 2
    return im
def packed(im):
    v = [im.getpixel((x, y)) for y in range(im.height) for x in range(im.width)]; bits = sum(c << 3*i for i, c in enumerate(v)); return bits.to_bytes((3*len(v)+7)//8+1, 'little')
if __name__ == '__main__':
    pics = [draw(40), draw(60)]
    if len(sys.argv) > 1:
        z = 8; out = Image.new('RGB', (2*z*(48+72+6), z*64))
        for k, bg in enumerate(((0x20, 9, 0x17), (0xff, 0xf3, 0xf7))):
            x0 = k*(48+72+6); out.paste(bg, (x0*z, 0, (x0+126)*z, z*64))
            for im, ox in zip(pics, (2, 52)):
                for y in range(im.height):
                    for x in range(im.width):
                        c = TONE[im.getpixel((x, y))]
                        if c: out.paste(tuple(bytes.fromhex(c)), ((x0+ox+x)*z, (y+2)*z, (x0+ox+x+1)*z, (y+3)*z))
        out.save(sys.argv[1])
    else:
        with open('user/desk/raspberry.h', 'w') as f:
            f.write('/* made by tools/raspberry.py: three bits a pixel, the lowest first */\n')
            for im in pics: b = packed(im); f.write('static const u8 rasp%d[] = {	/* %d x %d */\n' % (im.height, im.width, im.height) + ''.join('\t' + ', '.join(map(str, b[i:i+40])) + ',\n' for i in range(0, len(b), 40)) + '};\n')
