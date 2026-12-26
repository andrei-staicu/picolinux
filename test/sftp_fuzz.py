#!/usr/bin/env python3
"""Broken and random messages for user/sftp.c in the chroot of test/pc.sh: sftp_fuzz.py ROOT ROUNDS. It may refuse, but not crash or hang."""
import os, random, shutil, struct, subprocess, sys
root, rounds = sys.argv[1], int(sys.argv[2]); bad = 0; S = lambda b: struct.pack('>I', len(b)) + b; I = lambda *v: struct.pack('>%dI' % len(v), *v)
def message(r):
    t = r.choice([3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 200, r.randrange(256)]); p = r.choice([b'/tmp/fz', b'fz', b'/tmp', b'', b'..', b'/' * 300, b'a/../' * 40, b'/proc/self/stat', os.urandom(20)])
    h = I(4, r.choice([3, 3, 4, 0, 1, 99, 0xffffffff])); a = r.choice([I(0), I(15, 0, 5, 0, 0, 0o644, 1, 2), I(4, 0o600), I(0xffffffff), I(1, 0, 7)]); e = r.choice([b'limits@openssh.com', b'statvfs@openssh.com', b'posix-rename@openssh.com', b'x'])
    b = {3: S(p) + I(r.choice([1, 2, 26, 0x1a, 63])) + a, 4: h, 5: h + I(0, r.choice([0, 100, 0xffffffff]), r.choice([10, 32768, 0xffffffff])), 6: h + I(0, r.randrange(9000)) + S(os.urandom(r.randrange(9000))), 8: h, 10: h + a, 12: h, 18: S(p) + S(b'/tmp/fz2'), 20: S(b'/tmp/fz') + S(b'/tmp/fzl'), 200: S(e) + S(p) + S(p)}.get(t, S(p) + a)
    m = bytes([t]) + I(r.randrange(1 << 32)) + b
    if r.random() < .3: k = r.randrange(len(m)); m = m[:k] + os.urandom(r.randrange(1, 5)) + m[k + r.randrange(5):]
    n = len(m) if r.random() < .97 else r.choice([0, 1, 5, len(m) + 9, 0xffffffff, 0x7fffffff]); return struct.pack('>I', n) + m
for i in range(rounds):
    r = random.Random(i); data = I(5) + b'\1' + I(3) + b''.join(message(r) for _ in range(r.randrange(1, 60)))
    try: p = subprocess.run([shutil.which('chroot'), root, '/qemu-arm', '-0', 'sftp-server', '/bin/sh'], input=data, capture_output=True, timeout=20, env=dict(LD_LIBRARY_PATH='/lib', PATH='/bin', HOME='/root'))
    except subprocess.TimeoutExpired: print('round', i, 'hangs'); bad += 1; continue
    o, at, n = p.stdout, 0, 0
    while at + 4 <= len(o): k, = struct.unpack('>I', o[at:at + 4]); at += 4 + k; n += 1; bad += k > 4100
    if p.returncode not in (0, 1) or at != len(o): print('round', i, 'exit', p.returncode, at, len(o), p.stderr[-200:]); bad += 1
print(rounds, 'rounds,', bad, 'bad'); sys.exit(bool(bad))
