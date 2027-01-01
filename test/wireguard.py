#!/usr/bin/env python3
"""The package wireguard, on the board of test/dev/dev boot. The other end is WireGuard once more, written here in Python from its paper, with a tun
device of this computer behind it: no line in common with the board's. As root.  test/wireguard.py"""
import atexit, base64, fcntl, hashlib, hmac, os, select, socket, struct, subprocess, threading, sys, time; from onboard import *
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey as Priv, X25519PublicKey as Pub
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305 as AEAD
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
from cryptography.exceptions import InvalidTag
H = lambda *a: hashlib.blake2s(b''.join(a)).digest(); MAC = lambda k, d: hashlib.blake2s(d, key=k, digest_size=16).digest(); HM = lambda k, d: hmac.new(k, d, hashlib.blake2s).digest()
def KDF(n, k, d):
    t = HM(k, d); o = []; x = b''
    for i in range(n): x = HM(t, x + bytes([i + 1])); o.append(x)
    return o
def nonce(n): return bytes(4) + struct.pack('<Q', n)
raw = lambda p: p.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw); b64 = lambda b: base64.b64encode(b).decode()
CONSTR = b'Noise_IKpsk2_25519_ChaChaPoly_BLAKE2s'; IDENT = b'WireGuard v1 zx2c4 Jason@zx2c4.com'; C0 = H(CONSTR); H0 = H(C0, IDENT)
class End:
    def __init__(s, port, inner, dev, psk=bytes(32)):
        s.key = Priv.generate(); s.pub = raw(s.key); s.psk = psk; s.peer = None; s.addr = None; s.rx = {}; s.tx = None; s.made = 0; s.log = []; s.lose = False; s.begun = None; s.sent = []
        s.u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.u.bind((HOST, port)); s.port = port; s.tun = os.open('/dev/net/tun', os.O_RDWR); fcntl.ioctl(s.tun, 0x400454ca, struct.pack('16sH22x', dev.encode(), 0x1001))
        for c in (f'ip addr add {inner} dev {dev}', f'ip link set {dev} mtu 1380 up'): subprocess.run(c.split(), check=True)
        threading.Thread(target=s.run, daemon=True).start()
    def dh(s, a, b): return a.exchange(Pub.from_public_bytes(b))
    def run(s):
        while True:
            for f in select.select([s.u, s.tun], [], [])[0]:
                if f is s.u:
                    d, a = s.u.recvfrom(2000)
                    if s.lose: continue
                    try: s.came(d, a)
                    except InvalidTag: s.log.append('wrong')
                else:
                    d = os.read(s.tun, 2000)
                    if s.tx and d[0] >> 4 == 4: s.data(d)
    def data(s, d):
        idx, k = s.tx[:2]; n = s.tx[2]; s.tx[2] += 1; d += bytes(-len(d) % 16); m = struct.pack('<IIQ', 4, idx, n) + AEAD(k).encrypt(nonce(n), d, b''); s.sent.append(m); s.sent = s.sent[-9:]; s.u.sendto(m, s.addr)
    def came(s, d, a):
        k = d[0]; assert d[1:4] == bytes(3)
        if k in (1, 2): assert MAC(H(b'mac1----', s.pub), d[:-32]) == d[-32:-16], 'mac1'
        if k == 1:
            assert len(d) == 148; e, es, et = d[8:40], d[40:88], d[88:116]; c, = KDF(1, C0, e); h = H(H(H0, s.pub), e); c, q = KDF(2, c, s.dh(s.key, e)); them = AEAD(q).decrypt(nonce(0), es, h); h = H(h, es); assert them == s.peer, 'who?'
            c, q = KDF(2, c, s.dh(s.key, them)); ts = AEAD(q).decrypt(nonce(0), et, h); h = H(h, et); s.log.append(('hello', abs(struct.unpack('>Q', ts[:8])[0] - (1 << 62) - 10 - time.time()) < 400))
            x = Priv.generate(); ep = raw(x); c, = KDF(1, c, ep); h = H(h, ep); c, = KDF(1, c, s.dh(x, e)); c, = KDF(1, c, s.dh(x, them)); c, t, q = KDF(3, c, s.psk); h = H(h, t); i = int.from_bytes(os.urandom(4), 'little'); m = struct.pack('<II', 2, i) + d[4:8] + ep + AEAD(q).encrypt(nonce(0), b'', h)
            m += MAC(H(b'mac1----', them), m) + bytes(16); r, w = KDF(2, c, b''); s.rx[i] = [r, set()]; s.tx = [struct.unpack('<I', d[4:8])[0], w, 0]; s.addr = a; s.made = time.time(); s.u.sendto(m, a)
        elif k == 2:
            i, x, c, h = s.begun; assert struct.unpack('<I', d[8:12])[0] == i; e = d[12:44]; c, = KDF(1, c, e); h = H(h, e); c, = KDF(1, c, s.dh(x, e)); c, = KDF(1, c, s.dh(s.key, e)); c, t, q = KDF(3, c, s.psk); h = H(h, t); AEAD(q).decrypt(nonce(0), d[44:60], h); w, r = KDF(2, c, b''); s.rx[i] = [r, set()]; s.tx = [struct.unpack('<I', d[4:8])[0], w, 0]; s.addr = a; s.log.append('answered'); s.data(b'')
        elif k == 4:
            i, n = struct.unpack('<IQ', d[4:16]); r = s.rx[i]; p = AEAD(r[0]).decrypt(nonce(n), d[16:], b''); assert n not in r[1]; r[1].add(n); s.addr = a
            if p: l = struct.unpack('>H', p[2:4])[0]; assert len(p) % 16 == 0 and not any(p[l:]); s.log.append(('packet', '.'.join(map(str, p[12:16])), '.'.join(map(str, p[16:20])))); os.write(s.tun, p[:l])
    def begin(s, addr, ts=None):    # we call
        x = Priv.generate(); ep = raw(x); c, = KDF(1, C0, ep); h = H(H(H0, s.peer), ep); c, q = KDF(2, c, s.dh(x, s.peer)); es = AEAD(q).encrypt(nonce(0), s.pub, h); h = H(h, es); c, q = KDF(2, c, s.dh(s.key, s.peer)); t = ts or struct.pack('>QI', (1 << 62) + 10 + int(time.time()), 0); et = AEAD(q).encrypt(nonce(0), t, h); h = H(h, et)
        i = int.from_bytes(os.urandom(4), 'little'); m = struct.pack('<II', 1, i) + ep + es + et; m += MAC(H(b'mac1----', s.peer), m) + bytes(16); s.begun = (i, x, c, h); s.u.sendto(m, addr); return m
@atexit.register
def over(): [subprocess.run(['ip', 'link', 'del', d], capture_output=True) for d in ('vpn0', 'vpn1')]
over(); on('wireguard down 2> /dev/null; rm -rf /etc/wireguard'); clock(); install('wireguard'); B = '10.7.0.57'; before = int(on('free').split('Mem:')[1].split()[2])
k = on('wireguard key').split(); ok('key', (len(k), b64(raw(Priv.from_private_bytes(base64.b64decode(k[2]))))), (6, k[5])); sec, pub = k[2], base64.b64decode(k[5])
E = End(51820, '10.9.0.1/24', 'vpn0', psk=os.urandom(32)); E.peer = pub; subprocess.run('ip addr add 198.51.100.7/32 dev vpn0'.split(), check=True)
CONF = f'''[Interface]\nPrivateKey = {sec}   # mine\nAddress = 10.9.0.2/24, fd00::2/64\nDNS = 10.9.0.1\n\n[Peer]\nPublicKey = {b64(E.pub)}\nPresharedKey = {b64(E.psk)}\nAllowedIPs = 10.9.0.0/24, ::/0\nEndpoint = vpn.pico.test:51820\nPersistentKeepalive = 25\n'''
def up(t): on('cat > /tmp/t.conf', t); return on('wireguard up /tmp/t.conf; echo = $?')
ok('not running', on('wireguard'), 'wireguard: not running; wireguard up FILE.conf\n'); ok('only root', 'only root' in on("adduser guest > /dev/null 2>&1; su guest -c 'wireguard up x'"))
for what, t, w in (('no key', CONF.replace(sec, 'abc'), 'PrivateKey: this is no key'), ('no partner', CONF.split('[Peer]')[0], 'it needs a PrivateKey, an IPv4 Address and a [Peer]'), ('a name that is a command', CONF.replace('vpn.pico', '$(reboot)'), 'Endpoint: a name or an IPv4 address'), ('something else', 'hello\n', 'what is this?')): o = up(t); ok(f'file: {what}', w in o and '= 1' in o and sec not in o)
o = up(CONF); ok('up', ('connected' in o, '= 0' in o, 'Everything' in o)  , (True, True, False)); ok('the other end is content with the greeting', E.log[0], ('hello', True)); ok('the file is only for the owner', on('ls -ld /etc/wireguard /etc/wireguard/conf | cut -c1-10').split(), ['drwx------', '-rw-------'])
def ping(ip=None): return subprocess.run(['ping', '-c', '2', '-i', '.3', '-W', '4', ip or '10.9.0.2'], capture_output=True).returncode == 0
ok('ping both ways', (ping(), '1 received' in on('ping -c 1 10.9.0.1')), (True, True)); S = [x.replace(B, '10.9.0.2') for x in SH]; r = subprocess.run(S + ['cat > /tmp/b; cat /tmp/b'], input=(b := os.urandom(40000)), capture_output=True).stdout; ok('40 KB through ssh in the tunnel', r == b)
s = serve(8096, lambda q: (200, 'text/plain', 'from ' + q.client_address[0])); ok('the rest goes the usual way', on(f'wget -q -O - http://{HOST}:8096/'), 'from ' + B); subprocess.run('ip addr add 192.0.2.5/32 dev lo'.split()); atexit.register(lambda: subprocess.run('ip addr del 192.0.2.5/32 dev lo'.split(), capture_output=True))
# wrong packets, and the same once more
n = len([x for x in E.log if x[0] == 'packet']); [E.u.sendto(m, (B, E.addr[1])) for m in E.sent]; m = bytearray(E.sent[-1]); m[20] ^= 1; E.u.sendto(bytes(m), E.addr); [E.u.sendto(os.urandom(x), E.addr) for x in (1, 31, 32, 92, 148, 600)]; E.u.sendto(b'\4\0\0\0' + os.urandom(44), E.addr); time.sleep(2); ok('old, changed and senseless packets: no answer', len([x for x in E.log if x[0] == 'packet']) - n, 0); ok('and it goes on', ping())
old = struct.pack('>QI', (1 << 62) + 10 + 1000, 0); E.log.clear(); E.begin(E.addr, old); time.sleep(2); ok('we call: answered', 'answered' in E.log); ok('with the new keys', ping()); E.log.clear(); E.begin(E.addr, old); time.sleep(2); ok('the same stamp again: no answer', 'answered' in E.log, False); ok('it still works', ping())
E.lose = True; time.sleep(4); ok('nobody hears: no ping', ping(), False); E.lose = False; ok('and again', any(ping() for _ in range(12)))
if 'short' not in sys.argv: t = E.made; E.log.clear(); time.sleep(135); ok('new keys after two minutes', (ping(), E.made > t), (True, True)); ok('signs of life', len(E.rx) > 1)
# everything through it
print(on('free; cat /proc/buddyinfo; service; ps aux'))
o = up(CONF.replace('AllowedIPs = 10.9.0.0/24', 'AllowedIPs = 0.0.0.0/0')); ok('everything', (o, 'connected' in o and 'Everything from the board' in o), lambda r: r[1]); import http.server
x = http.server.ThreadingHTTPServer(('198.51.100.7', 8094), type('Q', (http.server.BaseHTTPRequestHandler,), {'do_GET': lambda q: (q.send_response(200), q.end_headers(), q.wfile.write(('from ' + q.client_address[0]).encode())), 'log_message': lambda *a: None})); threading.Thread(target=x.serve_forever, daemon=True).start()
ok('a server in the world sees the tunnel', on('wget -q -O - http://198.51.100.7:8094/'), 'from 10.9.0.2'); ok('ssh from this network still works', on('echo here'), 'here\n'); E.log.clear(); on('nslookup some.where.example'); ok('names are asked for through it, too', any(x[2] == '10.9.0.1' for x in E.log if x[0] == 'packet'))
subprocess.run(SH + ['reboot'], capture_output=True); time.sleep(12); ok('after a restart it is there by itself', any(ping() for _ in range(40)))
on('wireguard down'); ok('down', (on('wireguard'), on('ls /etc/init.d'), ping()), ('wireguard: not running; wireguard up FILE.conf\n', '', False)); ok('the usual way', on(f'wget -q -O - http://{HOST}:8096/'), 'from ' + B); ok('and the usual names', 'Address: 10.7.0.1' in on('nslookup some.where.example')); ok('memory is back, KB', int(on('sleep 2; free').split('Mem:')[1].split()[2]), lambda k: k > before - 12); on('rm -rf /etc/wireguard; pkg remove wireguard'); done()
