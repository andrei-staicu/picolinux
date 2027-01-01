"""net-check.py name|pictures IP [COUNT]: checks used by net-test.sh.
name: asks the network for pico.local, as a Mac or a phone does. pictures: random ones go in and must come back untouched."""
import os, socket, struct, sys, time

def name(ip):
    q = struct.pack('>6H', 0, 0, 1, 0, 0, 0) + b'\x04pico\x05local\x00' + struct.pack('>2H', 1, 1)
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(1)
    me = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); me.connect((ip, 9)); s.bind((me.getsockname()[0], 0))
    s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(me.getsockname()[0]))
    for _ in range(10):
        s.sendto(q, ('224.0.0.251', 5353))
        try: d, who = s.recvfrom(1500)
        except TimeoutError: continue
        if who[0] == ip and socket.inet_aton(ip) in d: break
    else: print('nobody answers to pico.local'); return 1
    # No IPv6 address: it has to say so at once, or a Mac waits five seconds at every connection.
    for t in 28, 1, 28:
        n = b'\x04PICO\x05local\x00'; s.settimeout(3)
        s.sendto(struct.pack('>6H', 7, 0, 1, 0, 0, 0) + n + struct.pack('>2H', t, 1), ('224.0.0.251', 5353)); d = s.recv(1500)
        if d[:12] != struct.pack('>6H', 7, 0x8400, 1, 5, 0, 0) or b'\x04pico\x05local\x00\x00\x01\x40' not in d: print('wrong answer', t, d); return 1
    return 0

def pictures(ip, count):
    bad = 0
    for i in range(count):
        px = os.urandom(19200); body = b'P5\n160 120\n255\n' + px; got = b''; why = 'different'
        try:
            s = socket.create_connection((ip, 80), timeout=60)
            s.sendall(b'POST /img? HTTP/1.1\r\nContent-Length: %d\r\n\r\n' % len(body) + body)
            while d := s.recv(4096): got += d
        except OSError as e: why = str(e)
        if got[-19200:] != px or why != 'different': bad += 1; print(f'picture {i}: {why}, {len(got)} bytes')
    print(f'{count - bad} of {count} pictures intact'); return bad

ip = sys.argv[2]
sys.exit(1 if (name(ip) if sys.argv[1] == 'name' else pictures(ip, int(sys.argv[3]))) else 0)
