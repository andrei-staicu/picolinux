#!/usr/bin/env python3
"""tls_test.py CLIENT: makes authorities and servers of every kind with OpenSSL, good and bad, and checks who is let in."""
import datetime, os, subprocess, sys, time, socket
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization as S
from cryptography.hazmat.primitives.asymmetric import rsa, ec, padding
from cryptography.x509.oid import NameOID, ExtendedKeyUsageOID as EKU
D = os.path.dirname(os.path.abspath(__file__)); W = '/tmp/pki'; os.makedirs(W, exist_ok=True)
now = datetime.datetime.now(datetime.timezone.utc); day = datetime.timedelta(days=1); keys = {}
def key(kind, who):
    if (kind, who) not in keys: keys[kind, who] = rsa.generate_private_key(65537, int(kind)) if kind.isdigit() else ec.generate_private_key({'p256': ec.SECP256R1(), 'p384': ec.SECP384R1()}[kind])
    return keys[kind, who]
N = lambda s: x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, s)])
def cert(sub, k, iss, ik, h, ca=False, names=(), frm=-1, to=30, eku=None, odd=False):
    b = x509.CertificateBuilder().subject_name(N(sub)).issuer_name(N(iss)).public_key(k.public_key()).serial_number(x509.random_serial_number()).not_valid_before(now + frm * day).not_valid_after(now + to * day)
    if ca is not None: b = b.add_extension(x509.BasicConstraints(ca, None), True)
    if names: b = b.add_extension(x509.SubjectAlternativeName([x509.DNSName(n) for n in names]), False)
    if eku: b = b.add_extension(x509.ExtendedKeyUsage([eku]), False)
    if odd: b = b.add_extension(x509.UnrecognizedExtension(x509.ObjectIdentifier('1.2.3.4'), b'x'), True)
    return b.sign(ik, h)
P = lambda c: c.public_bytes(S.Encoding.PEM)
port = 4500; bad = 0
def go(title, want, root='4096', mid='2048', leaf='p256', h=hashes.SHA256(), host='www.pico.test', args=(), rootstore=None, extra=(), midca=True, spoil=None, **kw):
    global port, bad; port += 1
    r, m, l = key(root, 'root'), key(mid, 'mid'), key(leaf, 'leaf'); rc = cert('Root ' + root, r, 'Root ' + root, r, h, True); mc = cert('Mid ' + mid, m, 'Root ' + root, r, h, midca)
    kw.setdefault('names', ['www.pico.test', '*.wild.test']); lc = cert('leaf', l, 'Mid ' + mid, m, h, **kw)
    if spoil: lc = cert('leaf', l, 'Mid ' + mid, key(mid, 'forger'), h, **kw)
    open(W + '/root.pem', 'wb').write(P(rc)); open(W + '/chain.pem', 'wb').write(b''.join(P(c) for c in ([lc, mc] if 'nomid' not in extra else [lc])))
    open(W + '/key.pem', 'wb').write(l.private_bytes(S.Encoding.PEM, S.PrivateFormat.TraditionalOpenSSL, S.NoEncryption()))
    subprocess.run([sys.executable, D + '/../tools/mkroots.py', W + '/roots', W + '/root.pem'], check=True, stdout=subprocess.DEVNULL)
    p = subprocess.Popen(['openssl', 's_server', '-accept', str(port), '-cert', W + '/chain.pem', '-cert_chain', W + '/chain.pem', '-key', W + '/key.pem', '-www', '-quiet', *args], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        try: socket.create_connection(('127.0.0.1', port)).close(); break
        except OSError: time.sleep(.05)
    env = dict(os.environ, SSL_CERT_FILE=rootstore or W + '/roots'); t = time.time()
    a = subprocess.run(['qemu-arm', sys.argv[1], str(port), host, *(['nocheck'] if 'nocheck' in extra else [])], capture_output=True, env=env, timeout=30).stdout.decode('latin1'); p.kill(); p.wait()
    got = a[9:].strip() if a.startswith('refused: ') else 'ok' if 'HTTP/1.0 200' in a else 'odd: ' + a[:200]
    ok = want in got; bad += not ok; print('ok   ' if ok else 'FAIL ', title, '' if ok and want == 'ok' else ': ' + got)
H = {256: hashes.SHA256(), 384: hashes.SHA384(), 512: hashes.SHA512()}
for r, m, l, h in (('4096', '2048', 'p256', 256), ('2048', '2048', '2048', 256), ('p384', 'p384', 'p256', 384), ('p384', 'p256', 'p384', 384), ('p256', 'p256', '3072', 256), ('4096', '4096', '4096', 512), ('3072', '3072', 'p256', 384)): go(f'{r} {m} {l} sha{h}', 'ok', r, m, l, H[h])
go('AES-128-GCM', 'ok', args=['-ciphersuites', 'TLS_AES_128_GCM_SHA256']); go('ChaCha20', 'ok', args=['-ciphersuites', 'TLS_CHACHA20_POLY1305_SHA256'])
go('wildcard', 'ok', host='a.wild.test'); go('wildcard is one level', 'another name', host='a.b.wild.test'); go('capital letters', 'ok', host='WWW.Pico.Test')
go('other name', 'another name', host='evil.test'); go('expired', 'expired', frm=-10, to=-1); go('not yet valid', 'not valid yet', frm=2)
go('unknown authority', 'vouches', rootstore=D + '/../user/share/ca-roots'); go('middle certificate missing', 'vouches', extra=['nomid']); go('middle is no authority', 'may not', midca=False)
go('for e-mail only', 'not for servers', eku=EKU.EMAIL_PROTECTION); go('for servers', 'ok', eku=EKU.SERVER_AUTH); go('unknown condition', 'condition', odd=True)
go('not checked on request', 'ok', host='evil.test', extra=['nocheck']); go('only TLS 1.2', 'TLS 1.3', args=['-tls1_2']); go('only P-256 key exchange', 'X25519', args=['-groups', 'P-256'])
go('only AES-256', 'TLS 1.3', args=['-ciphersuites', 'TLS_AES_256_GCM_SHA384'])
for m, h in (('2048', 256), ('4096', 512), ('p256', 256), ('p384', 384)): go('forged with ' + m, 'vouches', mid=m, h=H[h], spoil=1)
import certifi, warnings; warnings.simplefilter('ignore')
with open(W + '/self', 'wb') as f:
    for c in x509.load_pem_x509_certificates(open(certifi.where(), 'rb').read()): d = c.public_bytes(S.Encoding.DER); f.write(len(d).to_bytes(2, 'big') + d)
r = subprocess.run(['qemu-arm', sys.argv[1], 'self', W + '/self'], capture_output=True); print("Mozilla's list:", r.stdout.decode().strip()); bad += r.returncode
print(bad, 'wrong'); sys.exit(bad > 0)
