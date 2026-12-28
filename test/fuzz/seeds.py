# Good inputs for the fuzzer to begin with, as C: seeds.py DIRECTORY
import os, struct, sys, zlib
def out(name, l):
    with open(f'{sys.argv[1]}/seeds_{name}.h', 'w') as f:
        for i, b in enumerate(l): f.write(f'static const char seed{i}[] = {{{",".join(str(x - 256 if x > 127 else x) for x in b)}}};\n')
        f.write('const char *const seeds[] = {' + ','.join(f'seed{i}' for i in range(len(l))) + ',0}; const int seedlen[] = {' + ','.join(f'sizeof seed{i}' for i in range(len(l))) + ',0};\n')
def raw(d, level=9, how=zlib.Z_DEFAULT_STRATEGY): z = zlib.compressobj(level, zlib.DEFLATED, -15, 9, how); return z.compress(d) + z.flush()
text = open(__file__, 'rb').read(); block = (text * 40)[:32768]
packed = [raw(block), raw(block[:9000] + os.urandom(100) + b'\0' * 23668, 9, zlib.Z_FIXED), raw(b'\0' * 32768), raw(text[:1000] * 33, 0)[:9000]]
out('up', [b'\3\0' + p for p in packed] + [b'\1\x40' + raw(text[:512])] + [b'\x08\2' + struct.pack('<2I', len(packed[0]), len(packed[2])) + packed[0] + packed[2], b'\0\0\0\0', b'\x02\0' + bytes([255, 1, 1, 0, 0, 99, 0, 0, 255, 1, 2, 15, 240, 99, 0, 0, 16, 1, 3, 1, 0, 99, 0, 0, 8, 2, 9, 0, 0, 44, 7, 1] * 3)])
def op(o, b, k=0): b = b.encode('latin1') if isinstance(b, str) else b; b += b' ' * (-len(b) % 8 if len(b) > 255 else 0); return bytes([o | k << 4 | (128 if len(b) > 255 else 0), len(b) // 8 if len(b) > 255 else len(b)]) + b
kex = b'\0' * 0; name = lambda s: struct.pack('>I', len(s)) + s.encode()
def packet(p): pad = 8 - (len(p) + 5) % 8; pad += 8 * (pad < 4); return struct.pack('>IB', len(p) + pad + 1, pad) + p + b'\0' * pad
hello = b'SSH-2.0-x\r\n' + packet(b'\x14' + b'\1' * 16 + name('curve25519-sha256,kex-strict-c-v00@openssh.com') + name('ssh-ed25519') + name('chacha20-poly1305@openssh.com') * 2 + name('hmac-sha2-256') * 2 + name('none') * 2 + name('') * 2 + b'\0' * 5); dh = packet(b'\x1e' + struct.pack('>I', 32) + b'\x09' * 32)
qname = b'\x03www\x07example\x03com\0\0\1\0\1'
out('net', [op(6, 'status'), op(6, 'a?b=%20&c HTTP/1.1\r\nHost: 192.168.4.1\r\nOrigin: http://192.168.4.1\r\nContent-Length: 0\r\n\r\n') + op(11, b'\4'), op(7, 'digit HTTP/1.0\r\nHost: pico.local:80\r\nContent-Length: 9\r\nAuthorization: Basic eDp5\r\n\r\n123') + op(3, '456789'), op(13, b'\x0f') + op(6, 'x HTTP/1.1\r\nAuthorization: Basic eDp5enp6\r\n\r\n') * 3 + op(5, b'\x60'),
    op(2, b'\1') + op(3, hello) + op(3, dh), op(2, b'\1\1', 1) + op(3, hello[:100], 1) + op(5, b'\xff') + op(4, b'\4', 1), op(9, b'\x35\1\1\x32\4\x0a\7\0\x0a\x37\3\1\3\6\xff'), op(9, b'\x35\1\3\x36\4\x0a\7\0\x39\x32\4\x0a\7\0\x0a\xff'), op(10, qname), op(10, qname[:-4] + b'\0\x1c\0\1'), op(8, b'\3' + b'\0' * 5 + b'\1' + b'\0' * 6 + b'\4pico\5local\0\0\1\0\1'),
    op(13, b'\0') + op(2, b'\2') + op(13, b'\0') + op(13, b'\3') + op(12, b'\0\1') + op(3, 'hello') + op(12, b'\0\0'), op(13, b'\1') + op(13, b'\3') + op(12, b'\0\1') + op(4, b'\1', 1) + op(12, b'\0\0'), op(13, b'\2') + op(15, b'') + op(13, b'\3'), op(13, b'\6') + op(15, b'') + op(13, b'\7'), op(1, b'\1\0\0\0abcd'), op(0, b'\2' * 12 + b'\x08\x06\0\1\x08\0\6\4\0\1' + b'\2' * 20), op(14, 'dial a.b 80'), op(14, 'accept 70000')])
import gzip, io, tarfile
def tar(names, form):
    o = io.BytesIO(); t = tarfile.open(fileobj=o, mode='w', format=form)
    for n in names: i = tarfile.TarInfo(n); i.size = 5; t.addfile(i, io.BytesIO(b'hello'))
    i = tarfile.TarInfo('link'); i.type = tarfile.SYMTYPE; i.linkname = '/etc'; t.addfile(i); i = tarfile.TarInfo('dir'); i.type = tarfile.DIRTYPE; t.addfile(i); t.close(); return o.getvalue()
long = 'a' * 60 + '/' + 'b' * 70 + '/c'; pic = b'P5\n# x\n28 28\n255\n' + b'\0' * 200 + b'\xff' * 60 + b'\0' * 524
out('user', [b'\0\x1b' + pic, b'\0\x64' + pic, b'\1\0' + pic, b'\1\0P2\n3 9\n9\n' + b'1 2 9 ' * 9, b'\2\1' + tar(['x', 'a/b', '../y', '/z'], tarfile.GNU_FORMAT), b'\2\0' + gzip.compress(tar(['x', long], tarfile.GNU_FORMAT)), b'\3\1' + tar(['a/b/c', long], tarfile.USTAR_FORMAT)])
