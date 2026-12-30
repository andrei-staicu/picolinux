#!/usr/bin/env python3
"""The pictures that `view` draws, compared with PIL's: view.py ROOT RUN.sh. ROOT and RUN.sh come from test/pc.sh"""
import io, os, random, re, subprocess, sys
import numpy as np
from PIL import Image, ImageDraw
R, RUN = sys.argv[1:3]; os.makedirs(R + '/tmp/v', exist_ok=True); bad = 0; rnd = random.Random(4)
def scene(w, h):
    y, x = np.mgrid[0:h, 0:w]; a = np.stack([x * 255 // max(w - 1, 1), y * 255 // max(h - 1, 1), (np.sin(x / 9) * np.cos(y / 7) * 100 + 128)], 2).astype('uint8'); im = Image.fromarray(a); d = ImageDraw.Draw(im)
    d.ellipse((w * .2, h * .2, w * .6, h * .7), fill=(240, 30, 60)); d.rectangle((w * .5, h * .5, w * .9, h * .9), fill=(20, 200, 90)); return im
def shown(name, *opt):
    p = subprocess.run([RUN, '-c', f'export COLORTERM=truecolor; view {" ".join(opt)} /tmp/v/{name}'], capture_output=True); o = p.stdout.decode(); rows = []
    for l in o.split('\r\n')[:-1]:
        up, lo, a, b = [], [], None, None
        for m in re.finditer(r'\x1b\[(3|4)8;2;(\d+);(\d+);(\d+)m|\u2580', l):
            if m.group(0) == '\u2580': up.append(a); lo.append(b)
            elif m.group(1) == '3': a = tuple(map(int, m.group(2, 3, 4)))
            else: b = tuple(map(int, m.group(2, 3, 4)))
        rows.append(up)
        if lo and lo[0]: rows.append(lo)
    return p, rows
def check(name, im, most, *opt):
    global bad
    p, rows = shown(name, '-w', '60', '-t', '20', *opt)
    if name.endswith('.jpg'): im = Image.open(f'{R}/tmp/v/{name}'); most = 45 if im.width < 60 and (name[0] == 'p' or im.height > 100) else 20 if im.width < 9 else most	# there it is coarse: one point for each 8
    if not rows or p.returncode: print('FAIL ', name, p.returncode, p.stderr.decode()[-200:]); bad = 1; return
    a = np.array(rows, float); b = np.asarray(im.convert('RGB').resize((a.shape[1], a.shape[0]), Image.BOX), float); e = abs(a - b).mean(); fit = abs(a.shape[1] / a.shape[0] - im.width / im.height) / (im.width / im.height)
    good = e < most and (fit < .12 or min(im.size) < 30); print('ok   ' if good else 'FAIL ', f'{name:28} {im.width}x{im.height} -> {a.shape[1]}x{a.shape[0]}, off by {e:.1f} of 255', p.stderr.decode().strip()); bad |= not good
for w, h in ((300, 200), (37, 21), (1200, 700), (50, 400), (1, 1), (8, 8)):
    im = scene(w, h); s = f'{w}x{h}'
    for q, sub in ((90, 0), (75, 2), (85, 1)): im.save(f'{R}/tmp/v/a{s}-{sub}.jpg', quality=q, subsampling=sub); check(f'a{s}-{sub}.jpg', im, 9)
    im.save(f'{R}/tmp/v/p{s}.jpg', progressive=True); check(f'p{s}.jpg', im, 26)
    im.convert('L').save(f'{R}/tmp/v/g{s}.jpg'); check(f'g{s}.jpg', im.convert('L'), 9)
    im.save(f'{R}/tmp/v/r{s}.jpg', restart_marker_blocks=3); check(f'r{s}.jpg', im, 9)
    for mode in ('RGB', 'L', 'P', '1', 'RGBA', 'LA'):
        k = im.convert(mode) if mode != 'P' else im.quantize(16)
        if 'A' in mode: k.putalpha(Image.fromarray((np.indices((h, w))[1] * 255 // max(w - 1, 1)).astype('uint8')))
        k.save(f'{R}/tmp/v/{mode}{s}.png'); t = k.convert('RGBA'); f = Image.new('RGBA', k.size, 'white'); f.alpha_composite(t); check(f'{mode}{s}.png', f, 3)
im = scene(320, 180); im.save(R + '/tmp/v/x.ppm'); check('x.ppm', im, 2)
# damaged ones: an answer, no crash and no end of the shell
base = [open(f'{R}/tmp/v/{n}', 'rb').read() for n in ('a300x200-2.jpg', 'p300x200.jpg', 'RGB300x200.png', 'P300x200.png', 'r300x200.jpg')]; crash = 0; n = int(sys.argv[3]) if len(sys.argv) > 3 else 120
for i in range(n):
    b = bytearray(rnd.choice(base))
    for _ in range(rnd.choice((1, 3, 20))): b[rnd.randrange(2, min(len(b), rnd.choice((60, 700, len(b)))))] = rnd.randrange(256)
    if rnd.random() < .3: b = b[:rnd.randrange(len(b))]
    open(R + '/tmp/v/bad', 'wb').write(b); r = subprocess.run([RUN, '-c', 'view -w 60 -t 20 /tmp/v/bad > /dev/null'], capture_output=True, timeout=60)
    if r.returncode not in (0, 1) or b'fault' in r.stderr: crash += 1; open(f'/tmp/view-bad-{i}', 'wb').write(b); print('FAIL  damaged', i, r.returncode, r.stderr[-100:])
print('ok   ' if not crash else 'FAIL ', f'{n} damaged pictures, {crash} crashes'); sys.exit(bad or crash > 0)
