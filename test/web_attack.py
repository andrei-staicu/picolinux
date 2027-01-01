"""Broken and hostile HTTP requests against the board: web_attack.py [ADDRESS] [ROUNDS]. It must still answer afterwards."""
import os, random, socket, sys, time
ip = sys.argv[1] if len(sys.argv) > 1 else '10.7.0.60'; rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 60
random.seed(int(os.environ.get('SEED', 1)))
def conn():
    s = socket.create_connection((ip, 80), 20); s.settimeout(20); return s
def drain(s):
    n = 0
    try:
        while (d := s.recv(4096)): n += len(d)
    except OSError: pass
    s.close(); return n
def status():
    t = time.time()
    while time.time() - t < 60:
        try:
            s = conn(); s.sendall(b'GET /status HTTP/1.1\r\n\r\n'); d = b''
            while (x := s.recv(4096)): d += x
            s.close()
            if b'"free"' in d: return d.split(b'\r\n\r\n')[1].decode().strip()
        except OSError: pass
        time.sleep(1)
    sys.exit('FAIL: the board stopped answering')
print('before', status()); idle = []
kinds = {
 'garbage': lambda: os.urandom(random.randrange(1, 1500)),
 'garbage, whole header': lambda: os.urandom(random.randrange(1, 900)).replace(b'\r', b'') + b'\r\n\r\n',
 'long path': lambda: b'GET /' + b'a' * random.randrange(60, 1400) + b' HTTP/1.1\r\n\r\n',
 'shell characters': lambda: b'GET /' + random.choice([b'$(reboot)', b';reboot', b'`reboot`', b"'|reboot", b'\nreboot', b'&reboot', b'>x', b'%0areboot', b'../../data/etc/wifi']) + b' HTTP/1.1\r\n\r\n',
 'many filters': lambda: b'GET /img?' + b','.join([b'blur'] * 12) + b' HTTP/1.1\r\n\r\n',
 'false length': lambda: b'POST /img?blur HTTP/1.1\r\nContent-Length: ' + random.choice([b'99999999999', b'-5', b'0', b'x', b'4294967295']) + b'\r\n\r\nP5\n16 16\n255\n' + bytes(256),
 'false size': lambda: b'POST /digit HTTP/1.1\r\nContent-Length: 300\r\n\r\nP5\n' + random.choice([b'320 1024', b'65535 65535', b'0 0', b'4294967295 2', b'1 1']) + b'\n255\n' + os.urandom(280),
 'random picture': lambda: b'POST /digit HTTP/1.1\r\nContent-Length: 268\r\n\r\nP5\n16 16\n255\n' + os.urandom(256),
 'no end of header': lambda: b'GET / HTTP/1.1\r\n' + b'X: ' + b'y' * random.randrange(10, 3000),
}
for i in range(rounds):
    name = random.choice(list(kinds)); data = kinds[name]()
    try:
        s = conn()
        k = random.randrange(len(data)) if random.random() < .3 else len(data)
        s.sendall(data[:k])
        r = random.random()
        if r < .25: s.close()
        elif r < .4 and len(idle) < 3: idle.append(s)		# left open, silent
        else: s.settimeout(3); drain(s)
    except OSError: pass
    if i % 10 == 9: [s.close() for s in idle]; idle = []; print(i + 1, status())
[s.close() for s in idle]; time.sleep(2); print('after', status())
