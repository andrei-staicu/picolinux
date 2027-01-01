#!/usr/bin/env python3
"""A small update: only what is different between two versions, for a board that has exactly the older one.

  mkdelta.py OLD.up NEW.up OUT.upd        needs the Python package bsdiff4

Both are files as tools/mkimage.py writes them, signed or not. The head is that of a .up with another name in front, and where a .up has
0 it has the CRC-32 that the old image says of itself (at 0x7fff8, as mkimage.py seals it). Then, in blocks of 32 KB as in a .up, one step for every sector of 4 KB that changes:

  u16 sector, u32 CRC-32 of its new content, then until the sector is full: u16 N, u32 FROM, N bytes to add to the N bytes at FROM,
  u16 M, M bytes as they are. A sector 0xffff ends it.

The steps are in an order in which they can be done on the spot: FROM is read from the flash as it is at that step, with the new content
where a step before has written it. The boot stage (below 0x60000) comes last; it is put together in RAM and reads only its old self.
What this program writes it also carries out, and compares."""
import hashlib, os, struct, sys, zlib
S = 4096; SELF = 0x60000 // S; B = 32768; NOTES = range(0x7c, 0x7f)      # sectors that `update` uses itself: what is in them meanwhile is not what the image has
def image(path):
    d = open(path, 'rb').read(); n, = struct.unpack('<I', d[28:32]); at = 72 + 4 * n; r = b''
    if d[:8] != b'PICOUP01' or hashlib.sha256(d[72:]).digest() != d[40:72]: sys.exit(f'mkdelta: {path} is no system for `update`')
    for l in struct.unpack(f'<{n}I', d[72:at]): r += zlib.decompress(d[at:at + l], -15); at += l
    return d[8:24], r
def matches(a, b):      # (place in b, length, place in a), from bsdiff
    from bsdiff4 import core
    c, _, _ = core.diff(a, b); v = [core.decode_int64(c[i:i + 8]) for i in range(0, len(c), 8)] if isinstance(c, bytes) else [x for t in c for x in t]
    n = o = 0; r = []
    for x, y, z in zip(v[::3], v[1::3], v[2::3]):
        if x: r.append((n, x, o))
        n += x + y; o += x + z
    return r
def sectors(at, n): return range(at // S, (at + n - 1) // S + 1)
def steps(a, b):        # what lies behind the end of the old image nobody knows: those sectors are always written
    end = struct.unpack('<I', a[0x7fff4:0x7fff8])[0] // S; segs = matches(a[:end * S], b); a = a[:end * S].ljust(len(b), b'\xff'); size = len(b) // S; change = {i for i in range(size) if i >= end or a[i * S:i * S + S] != b[i * S:i * S + S]}
    want = {s: [] for s in change}        # per sector: (place in it, length, from)
    for n, l, o in segs:
        while l > 0:
            k = min(l, S - n % S)
            if n // S in want and not any(x in NOTES for x in sectors(o, k)): want[n // S].append((n % S, k, o))
            n += k; o += k; l -= k
    todo = {s for s in change if s >= SELF}; readers = {s: {} for s in todo}
    for s in todo:
        for _, k, o in want[s]:
            for d in sectors(o, k):
                if d in todo and d != s: readers[d][s] = readers[d].get(s, 0) + min(o + k, d * S + S) - max(o, d * S)
    order = []
    while todo:             # one that nobody needs any more, or the one that is missed least
        s = min(todo, key=lambda x: (sum(readers[x].values()), x)); order.append(s); todo.discard(s)
        for r in readers.values(): r.pop(s, None)
    order += sorted(s for s in change if s < SELF)
    now = bytearray(a); done = set(); out = b''; back = sorted((o, l, n) for n, l, o in segs)
    def sources(o, k):      # the same bytes as they are now: pieces (length, from or None)
        while k:
            j = min(k, S - o % S)
            if o // S not in done: yield j, o
            else:           # it was overwritten: where did these bytes go?
                for o2, l2, n2 in back:
                    if o2 <= o < o2 + l2:
                        p = n2 + o - o2; j = min(j, o2 + l2 - o, S - p % S); yield j, p if p // S not in NOTES and (p // S in done or p // S not in change) else None; break
                else: yield j, None
            o += j; k -= j
    for s in order:
        new = b[s * S:s * S + S]; at = 0; parts = []; boot = s < SELF; see = a if boot else now
        for p, k, o in want[s]:
            for j, f in sources(o, k) if not boot else [(k, o if o + k <= SELF * S else None)]:
                if f is not None and j >= 12 and sum(x == y for x, y in zip(new[p:p + j], see[f:f + j])) * 2 > j:
                    if parts and parts[-1][0] + parts[-1][1] == p and parts[-1][2] + parts[-1][1] == f: parts[-1] = (parts[-1][0], parts[-1][1] + j, parts[-1][2])
                    else: parts.append((p, j, f))
                p += j
        o = struct.pack('<HI', s, zlib.crc32(new)); first = True
        for p, j, f in parts + [(S, 0, 0)]:
            if p > at and first: o += struct.pack('<HI', 0, 0)
            if p > at or not first: o += struct.pack('<H', p - at) + new[at:p]
            if p == S: break
            o += struct.pack('<HI', j, f) + bytes((x - y) & 255 for x, y in zip(new[p:p + j], see[f:f + j])); at = p + j; first = False
        out += o
        if not boot: now[s * S:s * S + S] = new; done.add(s)
    return out + b'\xff\xff', len(order)
def apply(a, stream, size):     # as boot/update.c does it, with something else where the image has nothing for certain
    f = bytearray(a); f[NOTES[0] * S:NOTES[-1] * S + S] = os.urandom(len(NOTES) * S); ram = bytearray(f[:SELF * S]); i = 0
    while True:
        s, = struct.unpack_from('<H', stream, i); i += 2
        if s == 0xffff: f[:SELF * S] = ram; f[NOTES[0] * S:NOTES[-1] * S + S] = b'\xff' * len(NOTES) * S; return bytes(f)
        c, = struct.unpack_from('<I', stream, i); i += 4; n = b''
        while len(n) < S:
            k, o = struct.unpack_from('<HI', stream, i); i += 6; n += bytes((x + y) & 255 for x, y in zip(stream[i:i + k], f[o:o + k])); i += k
            k, = struct.unpack_from('<H', stream, i); i += 2; n += stream[i:i + k]; i += k
        assert len(n) == S and zlib.crc32(n) == c, f'sector {s}'
        if s < SELF: ram[s * S:s * S + S] = n
        else: assert s not in NOTES; f[s * S:s * S + S] = n
def make(old, new):
    (_, a), (version, b) = image(old), image(new); n = len(b); seal = a[0x7fff0:0x80000]; length, crc = struct.unpack('<4xII4x', seal)
    if seal[:4] != b'PICO' or zlib.crc32(a[:0x7fff0] + b'\xff' * 16 + a[0x80000:length]) != crc: sys.exit(f'mkdelta: {old} has no seal')
    st, count = steps(a, b); assert apply(a[:length] + os.urandom(0x200000 - length), st, n)[:n] == b
    w = st.ljust(-(-len(st) // B) * B, b'\xff'); p = []
    for i in range(0, len(w), B): z = zlib.compressobj(9, zlib.DEFLATED, -15); p.append(z.compress(w[i:i + B]) + z.flush())
    rest = struct.pack(f'<{len(p)}I', *map(len, p)) + b''.join(p)
    return struct.pack('<8s16sIIII', b'PICODL01', version, n, len(p), zlib.crc32(b), crc) + hashlib.sha256(rest).digest() + rest, count
if __name__ == '__main__':
    if len(sys.argv) != 4: sys.exit(__doc__)
    d, count = make(*sys.argv[1:3]); open(sys.argv[3], 'wb').write(d); print(f'{sys.argv[3]}: {len(d)} bytes, {count} sectors change')
