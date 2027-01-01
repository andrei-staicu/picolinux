#!/usr/bin/env python3
"""Lays boot stage, /usr/share, device tree, kernel, C library and root filesystem out in flash; writes .bin, .uf2 and .up.
0x7c000 to 0x7f000 belongs to `update` (boot/update.h)."""
import hashlib, os, struct, sys, zlib
boot, dtb, kern, root, libc, out, share = sys.argv[1:]
parts = [(0, boot, 0x60000), (0x60000, share, 0x1c000), (0x7f000, dtb, 0x1000), (0x80000, kern, 0xc8000), (0x148000, libc, 0xe000), (0x156000, root, 0xaa000)]
img = bytearray()
for off, path, room in parts:
    d = open(path, 'rb').read()
    assert len(d) <= room, f'{path}: {len(d)} > {room}'
    img += b'\xff' * (off - len(img)) + d
    print(f'  {0x10000000+off:#010x} {len(d):>8}  {path.split("/")[-1]}')
img += b'\xff' * (-len(img) % 4096)
# seal for `selftest`: magic, length and CRC-32 of the image (with these 16 bytes as 0xff)
assert img[0x7fff0:0x80000] == b'\xff' * 16
img[0x7fff0:0x80000] = struct.pack('<4sIII', b'PICO', len(img), zlib.crc32(img), 0)
open(out + '.bin', 'wb').write(img)
def blk(addr, data, i, n, fam, flags=0x2000):
    return struct.pack('<8I', 0x0A324655, 0x9E5D5157, flags, addr, 256, i, n, fam) + data.ljust(476, b'\0') + struct.pack('<I', 0x0AB16F30)
n = len(img) // 256
with open(out + '.uf2', 'wb') as f:
    # RP2350-E10 workaround block, as picotool writes it
    f.write(blk(0x10ffff00, b'\xef' * 256 + struct.pack('<I', 0x9957e304), 0, 2, 0xe48bff57, 0xa000))
    for i in range(n):
        f.write(blk(0x10000000 + i * 256, img[i*256:i*256+256], i, n, 0xe48bff59))
# for `update`: blocks of 32 KB, each packed by itself (boot/update.c)
B = 32768; whole = img + b'\xff' * (-len(img) % B); packed = []
for i in range(0, len(whole), B):
    z = zlib.compressobj(9, zlib.DEFLATED, -15); packed.append(z.compress(whole[i:i+B]) + z.flush())
rest = struct.pack(f'<{len(packed)}I', *map(len, packed)) + b''.join(packed)
with open(out + '.up', 'wb') as f:
    f.write(struct.pack('<8s16sIIII', b'PICOUP01', os.environ.get('VERSION', '?').encode(), len(whole), len(packed), zlib.crc32(whole), 0) + hashlib.sha256(rest).digest() + rest)
print(f'  update file: {72 + len(rest)} bytes')
print(f'  flash used: {len(img)} bytes')
