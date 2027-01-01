#!/usr/bin/env python3
"""Signs a new version of the system with a key of yours, so that a board takes only what you have signed. Needs nothing but Python 3.

  sign.py key [SECRETFILE]                 makes the key, once, and prints its public half for /etc/pkg.conf: `key ...`
  sign.py sign FILE.up OUT.up [SECRETFILE]
  sign.py index FILE OUT [SECRETFILE]      the list of a repository that `mkrepo.py build RECIPES OUT -` has made without a key

SECRETFILE is ~/.picolinux/secret-key when it is not given. Whoever has it can put programs on every board that trusts the key; who loses it
has to give the boards another one by hand. The same file works with mkrepo.py, which signs packages. Ed25519 as in RFC 8032, written for clarity:
its time depends on the key, so use it on a computer of your own."""
import hashlib, os, sys
P = 2**255 - 19; L = 2**252 + 27742317777372353535851937790883648493; D = -121665 * pow(121666, P - 2, P) % P
def h(b): return hashlib.sha512(b).digest()
def add(a, b):
    x = (a[1] - a[0]) * (b[1] - b[0]) % P; y = (a[1] + a[0]) * (b[1] + b[0]) % P; t = 2 * a[3] * b[3] * D % P; z = 2 * a[2] * b[2] % P
    return (y - x) * (z - t) % P, (z + t) * (y + x) % P, (z - t) * (z + t) % P, (y - x) * (y + x) % P
def mul(k, p):
    r = (0, 1, 1, 0)
    while k:
        if k & 1: r = add(r, p)
        p = add(p, p); k >>= 1
    return r
def pack(p): z = pow(p[2], P - 2, P); return (p[1] * z % P | (p[0] * z % P & 1) << 255).to_bytes(32, 'little')
BY = 4 * pow(5, P - 2, P) % P; BX = 15112221349535400772501151409588531511454012693041857206046113283949847762202; B = (BX, BY, 1, BX * BY % P)
def parts(seed): d = h(seed); a = int.from_bytes(d[:32], 'little'); return a & (1 << 254) - 8 | 1 << 254, d[32:]
def public(seed): return pack(mul(parts(seed)[0], B))
def sign(seed, m):
    a, pre = parts(seed); r = int.from_bytes(h(pre + m), 'little') % L; R = pack(mul(r, B))
    return R + ((r + int.from_bytes(h(R + public(seed) + m), 'little') * a) % L).to_bytes(32, 'little')
def signed(d, seed):   # as in mkrepo.py
    if d[:8] not in (b'PICOUP01', b'PICODL01') or hashlib.sha256(d[72:]).digest() != d[40:72]: sys.exit('sign: this is no system for `update`, or it is damaged')
    body = d[72:-72] if d[-72:-64] == b'PICOSIG1' else d[72:]
    body += b'PICOSIG1' + sign(seed, d[:40] + hashlib.sha256(body).digest()); return d[:40] + hashlib.sha256(body).digest() + body
if __name__ == '__main__':
    v = sys.argv[1:]; n = {'key': 1, 'sign': 3, 'index': 3}.get(v[0] if v else '')
    if not n or not n <= len(v) <= n + 1: sys.exit(__doc__)
    f = v[n] if len(v) > n else os.path.expanduser('~/.picolinux/secret-key')
    if v[0] == 'key' and not os.path.exists(f):
        os.makedirs(os.path.dirname(os.path.abspath(f)), mode=0o700, exist_ok=True)
        with os.fdopen(os.open(f, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), 'w') as o: o.write(os.urandom(32).hex() + '\n')
    if not os.path.exists(f): sys.exit('sign: there is no key yet: sign.py key')
    seed = bytes.fromhex(open(f).read().strip()); assert len(seed) == 32
    if v[0] == 'key': print('key', public(seed).hex())
    elif v[0] == 'index':
        b = open(v[1], 'rb').read(); b = b[:b.rfind(b'\nsignature ') + 1] or b
        if not b.startswith(b'#picolinux packages\n') or not b.endswith(b'\n'): sys.exit('sign: this is no list of packages')
        open(v[2], 'wb').write(b + b'signature ' + sign(seed, b).hex().encode() + b'\n')
    else: d = signed(open(v[1], 'rb').read(), seed); open(v[2], 'wb').write(d)
