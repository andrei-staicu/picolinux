#!/usr/bin/env python3
"""Sends a file or a picture from the Mac to /tmp on the Pico over USB. No extra libraries.
   python3 send.py picture.jpg     -> /tmp/picture.pgm (grayscale, at most 160 px)
   python3 send.py script.sh       -> /tmp/script.sh
Close `screen` first (Ctrl-A, then K, then Y)."""
import glob, os, select, struct, subprocess, sys, tempfile, termios, time, tty

def bmp_to_pgm(d):
    off, = struct.unpack_from('<I', d, 10); w, h, _, bpp = struct.unpack_from('<iiHH', d, 18)
    assert bpp in (24, 32), 'unexpected BMP'
    n, row = bpp // 8, (w * bpp + 31) // 32 * 4
    out = bytearray()
    for y in range(abs(h)):
        o = off + (y if h < 0 else h - 1 - y) * row
        for x in range(w):
            b, g, r = d[o + x*n:o + x*n + 3]
            out.append((299*r + 587*g + 114*b) // 1000)
    return b'P5\n%d %d\n255\n' % (w, abs(h)) + out

if len(sys.argv) < 2: sys.exit(__doc__)
src = sys.argv[1]; name, ext = os.path.splitext(os.path.basename(src))
if ext.lower() in ('.jpg', '.jpeg', '.png', '.heic', '.gif', '.tif', '.tiff'):
    t = os.path.join(tempfile.mkdtemp(), 'x.bmp')
    subprocess.run(['sips', '-s', 'format', 'bmp', '-Z', '160', src, '--out', t], check=True, stdout=subprocess.DEVNULL)
    data, ext = bmp_to_pgm(open(t, 'rb').read()), '.pgm'
else: data = open(src, 'rb').read()
name = ''.join(c if c.isalnum() else '_' for c in name if c.isascii())[:20] or 'f'
ports = sys.argv[2:3] or glob.glob('/dev/cu.usbmodem*')
if not ports: sys.exit('No Pico found (/dev/cu.usbmodem*).')
fd = os.open(ports[0], os.O_RDWR | os.O_NOCTTY); tty.setraw(fd)
def until(mark, secs):
    buf, end = b'', time.time() + secs
    while mark not in buf:
        if not select.select([fd], [], [], max(0, end - time.time()))[0]: sys.exit('The Pico does not answer: ' + repr(buf[-200:]))
        buf += os.read(fd, 1024)
    return buf
time.sleep(0.5); termios.tcflush(fd, termios.TCIFLUSH)
os.write(fd, b'\x03'); time.sleep(0.3)
os.write(fd, b'rx /tmp/%s %d\r' % ((name + ext).encode(), len(data))); until(b'ready', 5)
for i in range(0, len(data), 64): os.write(fd, data[i:i+64])
ok = b'%d of %d bytes' % (len(data), len(data)) in until(b' bytes', 15)
print('sent: ' if ok else 'transfer incomplete: ', f'/tmp/{name}{ext}', len(data), 'bytes')
if ok and ext == '.pgm': print(f'on the Pico:  img /tmp/{name}{ext} blur edges')
