#!/usr/bin/env python3
"""Writes the certificate authorities a TLS client trusts: mkroots.py OUT [PEM]  (default: Mozilla's list from certifi).
Each entry: 16 bytes of SHA-256 of the name, type (1 RSA with exponent 65537, 2 P-256, 3 P-384), 0, length (2 bytes, big endian), modulus or X and Y."""
import hashlib, sys, warnings
warnings.simplefilter('ignore')
from cryptography import x509
from cryptography.hazmat.primitives.asymmetric import rsa, ec
if len(sys.argv) > 2: pem = sys.argv[2]
else: import certifi; pem = certifi.where()
out = {}; left = 0
for c in x509.load_pem_x509_certificates(open(pem, 'rb').read()):
    k = c.public_key(); n = hashlib.sha256(c.subject.public_bytes()).digest()[:16]
    if isinstance(k, rsa.RSAPublicKey) and k.public_numbers().e == 65537 and k.key_size <= 4096: t, d = 1, k.public_numbers().n.to_bytes(k.key_size // 8, 'big')
    elif isinstance(k, ec.EllipticCurvePublicKey) and k.key_size in (256, 384): p = k.public_numbers(); s = k.key_size // 8; t, d = (2 if s == 32 else 3), p.x.to_bytes(s, 'big') + p.y.to_bytes(s, 'big')
    else: left += 1; continue
    out[n + bytes([t, 0]) + len(d).to_bytes(2, 'big') + d] = 1
b = b''.join(sorted(out)); open(sys.argv[1], 'wb').write(b); print(len(out), 'authorities,', len(b), 'bytes,', left, 'left out')
