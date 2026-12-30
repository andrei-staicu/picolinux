# pack.py MODEL.bin TOK.bin BITS OUT: a llama2.c model, each row of its matrices in whole numbers of 8 or 4 bits with one factor
import struct, sys, numpy as np
m, t, bits, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
b = open(m, 'rb').read(); dim, hid, L, H, KV, V, C = struct.unpack('7i', b[:28]); w = np.frombuffer(b, '<f4', offset=28).copy(); at = 0
def take(*s):
    global at; n = int(np.prod(s)); r = w[at:at + n].reshape(s); at += n; return r
kd = dim // H * KV
emb = take(V, dim); ra = take(L, dim); q = take(L, dim, dim); k = take(L, kd, dim); v = take(L, kd, dim); o = take(L, dim, dim); rf = take(L, dim); w1 = take(L, hid, dim); w2 = take(L, dim, hid); w3 = take(L, hid, dim); rn = take(dim)
def mat(a, bits):
    top = 127 if bits == 8 else 7; r = b''
    for row in a:
        best = None
        for f in ([1.0] if bits == 8 else np.linspace(.6, 1, 21)):	# for 4 bits: cutting the biggest a little is often better
            s = np.abs(row).max() * f / top or 1.0; x = np.clip(np.round(row / s), -top, top); e = ((x * s - row) ** 2).sum()
            if best is None or e < best[0]: best = e, s, x.astype(np.int8)
        s, x = best[1:]
        if bits == 4: x = np.concatenate([x, np.zeros(-len(x) % 8, np.int8)]) + 8; x = (x[0::2] | x[1::2] << 4).astype(np.uint8)
        r += struct.pack('<f', s) + x.tobytes()
    return r
r = struct.pack('<4s8i', b'LYNM', dim, hid, L, H, KV, V, C, bits)
tb = open(t, 'rb').read(); p = 4; tok = b''
for i in range(V):
    sc, n = struct.unpack('<fi', tb[p:p + 8]); tok += struct.pack('<fB', sc, n) + tb[p + 8:p + 8 + n]; p += 8 + n
tok += bytes(-len(tok) % 4); r += struct.pack('<i', len(tok)) + tok + mat(emb, 8) + rn.tobytes()
for l in range(L): r += ra[l].tobytes() + mat(q[l], bits) + mat(k[l], bits) + mat(v[l], bits) + mat(o[l], bits) + rf[l].tobytes() + mat(w1[l], bits) + mat(w2[l], bits) + mat(w3[l], bits)
open(out, 'wb').write(r); print(out, len(r))
