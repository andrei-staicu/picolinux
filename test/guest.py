#!/usr/bin/env python3
"""A guest for test/own-net.sh: guest.py INTERFACE [MAC [WANTED]] asks for an address; guest.py name NAME [TYPE] asks for a name."""
import os, socket, struct, sys
if sys.argv[1] == 'name':
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(5); kind = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    q = struct.pack('>6H', 7, 0x100, 1, 0, 0, 1) + b''.join(bytes([len(x)]) + x.encode() for x in sys.argv[2].split('.')) + b'\0' + struct.pack('>HH', kind, 1); s.sendto(q + b'\0\0\x29\x04\xd0\0\0\0\0\0\0', ('192.168.4.1', 53)); a = s.recv(512)
    assert a[:2] == q[:2] and a[2] & 0x80 and a[3] & 15 == 0; print(socket.inet_ntoa(a[-4:]) if a[7] else 'none'); sys.exit()
mac = bytes.fromhex((sys.argv[2] if len(sys.argv) > 2 else '02:00:00:00:00:55').replace(':', ''))
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.setsockopt(1, socket.SO_REUSEADDR, 1); s.setsockopt(1, socket.SO_BROADCAST, 1); s.setsockopt(1, 25, sys.argv[1].encode()); s.bind(('', 68)); s.settimeout(6); x = os.urandom(4)
def ask(kind, *more):
    o = bytes([53, 1, kind]) + b''.join(bytes([c, len(d)]) + d for c, d in more) + b'\x37\x04\x01\x03\x06\x0c\xff'
    s.sendto(struct.pack('!4B4sHH16s', 1, 1, 6, 0, x, 0, 0x8000, b'') + mac + bytes(10 + 192) + b'\x63\x82\x53\x63' + o.ljust(60, b'\0'), ('255.255.255.255', 67))
    while True:
        a = s.recv(1500)
        if a[4:8] == x and a[0] == 2: break
    o = {}; i = 240
    while a[i] != 255:
        if a[i]: o[a[i]] = a[i + 2:i + 2 + a[i + 1]]; i += a[i + 1] + 2
        else: i += 1
    return a[16:20], o
ip = socket.inet_ntoa
if len(sys.argv) > 3: print('refused' if ask(3, (50, socket.inet_aton(sys.argv[3])))[1][53] == b'\6' else 'given'); sys.exit()
y, o = ask(1); assert o[53] == b'\2'; y2, o = ask(3, (50, y), (54, o[54])); assert o[53] == b'\5' and y == y2; print(ip(y), 'mask', ip(o[1]), 'router', ip(o[3]), 'names', ip(o[6]))
