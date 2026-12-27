#!/usr/bin/env python3
"""ELF (linked at 0 with --emit-relocs) -> bFLT v4, GOTPIC, executable in place."""
import struct, subprocess, sys
elf, out, stack = sys.argv[1], sys.argv[2], int(sys.argv[3], 0)
d = open(elf, 'rb').read()
sh, = struct.unpack_from('<I', d, 32); entry, = struct.unpack_from('<I', d, 24)
es, n, sx = struct.unpack_from('<HHH', d, 46)
S = [struct.unpack_from('<10I', d, sh + i*es) for i in range(n)]
nm = lambda s: d[S[sx][4]+s[0]:].split(b'\0', 1)[0].decode()
by = {nm(s): s for s in S}
sec = lambda k: d[by[k][4]:by[k][4]+by[k][5]]
text, data = sec('.text'), sec('.data')
tl = len(text); assert by['.data'][3] == tl, (hex(by['.data'][3]), hex(tl))
end = by['.bss'][3] + by['.bss'][5] if '.bss' in by else tl + len(data)
got = data.index(b'\xff\xff\xff\xff') + tl
rel = []
for s in S:
    if s[1] != 9: continue
    tgt = nm(S[s[7]])
    if tgt not in ('.text', '.data'): continue
    for o in range(s[4], s[4]+s[5], 8):
        a, i = struct.unpack_from('<II', d, o)
        if i & 255 == 2:                       # R_ARM_ABS32
            assert tgt == '.data', f'absolute relocation in text at {a:#x}'
            if a >= got: rel.append(a)
# An address in the table (GOT) is moved with the code when it is below the end of the code, and with the data otherwise.
# The compiler may use a point behind the end of a section, so make sure that all of them are on the side where they belong.
sy = by['.symtab']; ti = S.index(by['.text'])
for s in S:
    if s[1] != 9 or nm(S[s[7]]) != '.text': continue
    for o in range(s[4], s[4]+s[5], 8):
        a, i = struct.unpack_from('<II', d, o)
        if i & 255 == 26:                      # R_ARM_GOT_BREL
            v, _, _, _, x = struct.unpack_from('<IIBBH', d, sy[4] + (i >> 8)*16 + 4)
            assert x != ti or v < tl, f'the address {v:#x}, used at {a:#x}, is behind the code'
H = 64
hdr = b'bFLT' + struct.pack('>9I', 4, H + (entry & ~1) | 1, H + tl, H + tl + len(data), H + end,
      stack, H + tl + len(data), len(rel), 2) + struct.pack('>I', 0) + b'\0'*20
assert len(hdr) == H
open(out, 'wb').write(hdr + text + data + b''.join(struct.pack('>I', r) for r in rel))
print(f'{out}: text {tl} data {len(data)} bss {end-tl-len(data)} stack {stack} relocs {len(rel)}')
