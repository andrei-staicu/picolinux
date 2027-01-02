#!/usr/bin/env python3
"""`update` without a file, on a simulated board: from the question to the new system. As root, after test/dev/setup.sh.

  test/update.py [IMAGE]         IMAGE is build/picolinux-desktop or build/picolinux: its .uf2 starts, and its .bin with a
                                 higher number is the new version
  test/update.py [IMAGE] OLD.uf2 the way of those who have a version from before: `pkg upgrade` there, to IMAGE as it is

The server is a wrong one, a slow one and a good one in turn; it notes what the board has asked for."""
import fcntl, hashlib, http.server, os, pty, re, select, struct, subprocess, sys, tempfile, termios, threading, time, zlib
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); IMG = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else D + '/build/picolinux-desktop'); OLD = sys.argv[2] if len(sys.argv) > 2 else None
NAME = 'picolinux-desktop' if 'desktop' in os.path.basename(IMG) else 'picolinux'; W = tempfile.mkdtemp(); IP = '10.7.0.57'; bad = 0; asked = []; how = {'cut': 0, 'down': False}
HERE = re.search(r'^export VERSION=(\S+)', open(D + '/build.sh').read(), re.M)[1]; NEXT = HERE[:-1] + chr(ord(HERE[-1]) + 1) if HERE[-1] < '9' else HERE[:-2] + chr(ord(HERE[-2]) + 1) + '0'
SSH = 'sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -o ConnectTimeout=20'.split()

def ok(what, got, want=True):
    global bad
    good = want(got) if callable(want) else got == want; print('ok   ' if good else 'FAIL ', what, flush=True)
    if not good: bad = 1; print('      got:', got if isinstance(got, bool) else repr(got), '' if callable(want) else f'\n      expected: {want!r}', flush=True)
def on(cmd, user='root', limit=240):
    r = subprocess.run(SSH + [f'{user}@{IP}', cmd], capture_output=True, text=True, timeout=limit, stdin=subprocess.DEVNULL); return re.sub(r'\x1b\[[0-9;]*m', '', r.stdout + r.stderr).replace('\r', '')
def typed(cmd, answer, until, limit=1200):       # in a terminal: says ANSWER when the question comes, and reads on up to UNTIL
    pid, fd = pty.fork()
    if not pid: os.environ['TERM'] = 'xterm-256color'; os.execvp('sshpass', SSH[:3] + ['ssh', '-tt'] + SSH[4:] + ['root@' + IP, cmd])
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack('4H', 30, 100, 0, 0)); out = ''; end = time.time() + limit; said = False
    while time.time() < end:
        if select.select([fd], [], [], .2)[0]:
            try: b = os.read(fd, 4096)
            except OSError: break
            if not b: break
            out += b.decode('utf-8', 'replace')
        if not said and '[y/N]' in out: os.write(fd, answer.encode()); said = True
        if until and until in out: break
    os.close(fd); os.waitpid(pid, 0); return re.sub(r'\x1b\[[0-9;]*[mK]', '', out).replace('\r', '')

def system(version):       # the image that was built, with another number: the program, os-release and the seal
    d = bytearray(open(IMG + '.bin', 'rb').read()); n = 0
    for a, b in ((HERE + '\0', version + '\0'), (HERE + '"', version + '"')):
        assert len(a) == len(b); n += d.count(a.encode()); d = d.replace(a.encode(), b.encode())
    assert n >= 2; d[0x7fff0:0x80000] = b'\xff' * 16; d[0x7fff0:0x80000] = struct.pack('<4sIII', b'PICO', len(d), zlib.crc32(d), 0)
    B = 32768; w = bytes(d) + b'\xff' * (-len(d) % B); p = []
    for i in range(0, len(w), B): z = zlib.compressobj(9, zlib.DEFLATED, -15); p.append(z.compress(w[i:i + B]) + z.flush())
    r = struct.pack(f'<{len(p)}I', *map(len, p)) + b''.join(p); return struct.pack('<8s16sIIII', b'PICOUP01', version.encode(), len(w), len(p), zlib.crc32(w), 0) + hashlib.sha256(r).digest() + r
def tool(*a): return subprocess.run([sys.executable, *a], check=True, capture_output=True, text=True, env={**os.environ, 'NEWS': W + '/news.txt'}).stdout
def later(v): return v[:-1] + chr(ord(v[-1]) + 1) if v[-1] < '9' else v[:-2] + chr(ord(v[-2]) + 1) + '0'
def small(a, b):        # the small update from one of these systems to another
    for n, d in (('a', a), ('b', b)): open(f'{W}/{n}.up', 'wb').write(d)
    f = f'{W}/{NAME}.upd'; tool(D + '/tools/mkdelta.py', W + '/a.up', W + '/b.up', f); return f
def catalog(up, key='secret', serial=None, *less):       # as it is made for the real one: the list without a key, then signed
    R = W + '/repo'; subprocess.run(['rm', '-rf', R]); os.makedirs(R); s = []
    if up: s = [f'{W}/{NAME}.up', f'{W}/{"picolinux" if NAME != "picolinux" else "picolinux-desktop"}.up']; open(s[0], 'wb').write(up); open(s[1], 'wb').write(OTHER)
    tool(D + '/tools/mkrepo.py', 'build', W + '/in', R, '-', *s, *less); i = open(R + '/index.unsigned').read()
    if serial: i = re.sub(r'#serial \d+', f'#serial {serial}', i); open(R + '/index.unsigned', 'w').write(i)
    tool(D + '/tools/sign.py', 'index', R + '/index.unsigned', R + '/index', f'{W}/{key}'); asked.clear(); how.update(cut=0)
class Server(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        asked.append(self.path)
        try: d = open(W + '/repo' + self.path.removeprefix('/repo'), 'rb').read()
        except OSError: self.send_error(404); return
        self.send_response(200); self.send_header('Content-Length', str(len(d))); self.end_headers()
        try: self.wfile.write(d[:how['cut']] if how['cut'] and self.path.endswith('.up') else d)
        except OSError: pass
    def log_message(self, *a): pass
def serve():
    http.server.ThreadingHTTPServer.allow_reuse_address = True; s = http.server.ThreadingHTTPServer(('10.7.0.1', 8088), Server); threading.Thread(target=s.serve_forever, daemon=True).start(); return s
def fetched(): return [x for x in asked if x.endswith(('.up', '.upd'))]
def back(limit=900):
    end = time.time() + limit
    while time.time() < end:
        time.sleep(3)
        try:
            if 'here' in on('echo here', limit=25): return True
        except subprocess.TimeoutExpired: pass
    return False
def free(): return int(on("df -k /data | tail -1 | awk '{print $4}'").split()[0].rstrip('K'))

def fill(low, high):       # /data, until LOW <= KB free < HIGH and it stays so: what a file really takes, and when old blocks count as free, is up to JFFS2
    on('rm -f /data/fill*'); n = same = 0; left = -1
    while n < 60 and same < 3:
        on('sync; sleep 2'); was, left = left, free(); n += 1; same = same + 1 if left == was and low <= left < high else 0
        if left < low: on('rm -f $(ls /data/fill* | tail -1)')
        elif left >= high: on(f'head -c {max(4, (left - low) * 3 // 4) * 1024} /dev/urandom > /data/fill{n:02}')
    return left

os.makedirs(W + '/in/small'); open(W + '/in/small/small.sh', 'w').write('echo a small package\n'); open(W + '/in/small/pkg.txt', 'w').write('version 1.0\ntext A small one\nbin small.sh\n')
KEY = tool(D + '/tools/sign.py', 'key', W + '/secret'); tool(D + '/tools/sign.py', 'key', W + '/other'); OTHER = b'PICOUP01' + b'77.0'.ljust(16, b'\0') + bytes(16); OTHER += hashlib.sha256(b'no').digest() + b'no'
open(W + '/news.txt', 'w').write(f'= {NEXT}\n- Cakes: they are baked on the board now, and this line is long enough that it has to go on in a second one on the screen.\n- Fixed: the oven.\n= {HERE}\n- Old: what this board has already.\n')
new = system(NEXT); KEEP = 'cat /root/note; small; pkg list | wc -l'; OUT = f'PicoLinux {NEXT} is out, this is {HERE}.\n'
def start(uf2):
    if subprocess.run([D + '/test/dev/dev', 'boot', uf2], stdout=subprocess.DEVNULL).returncode: sys.exit('the board did not start')
    subprocess.run(SSH + ['root@' + IP, 'cat > /etc/pkg.conf; echo keep me > /root/note'], input=f'repo http://10.7.0.1:8088/repo\n{KEY}', text=True)
server = serve()
try:
    if OLD:
        start(OLD); was = on('. /etc/os-release; echo $VERSION_ID').strip(); up = open(IMG + '.up', 'rb').read(); catalog(up)
        ok(f'{was}: the list with news in it, a package', on('pkg update; pkg install small | grep -c installed'), lambda o: re.fullmatch(rf'PicoLinux {HERE} is out, this is {was}: (pkg upgrade|update)\n1 packages\n1\n', o))
        o = typed('pkg upgrade', 'y\n', 'Do not cut the power'); ok('pkg upgrade: asks, fetches, restarts', 'Do not cut the power' in o or o); ok('the board is back', back())
        ok('the new version', on('. /etc/os-release; echo $VERSION_ID').strip(), HERE); ok('files and packages stay', on(KEEP), 'keep me\na small package\n1\n'); ok('selftest', 'everything works' in on('selftest')); sys.exit(bad)
    start(IMG + '.uf2'); catalog(new); on('pkg update; pkg install small')
    ok('the board does not ask by itself', [x for x in asked if x != '/repo/index' and 'small' not in x], []); asked.clear(); whole = free()
    o = on('update -n'); ok('-n: what is out', o.startswith(OUT) or o); ok('its news, and only its', [('they are baked' in o), ('the oven' in o), ('has already' in o)], [True, True, False]); ok('news fit the screen', max(map(len, o.split('\n'))), lambda n: n <= 110)
    ok('-n: only the list is fetched', asked, ['/repo/index']); ok('without a terminal it does not ask', on('update').split('\n')[-2], '`update -y` installs it without a question.')
    for a in ('n\n', '\n', 'x\n'): ok(f'the answer {a!r}', typed('update', a, None), lambda o: o.endswith('Nothing was changed.\n'))
    ok('nothing was fetched for that', fetched(), [])
    on('adduser guest > /dev/null 2>&1; echo guest:moonlight | chpasswd'); ok('somebody else than root', on('su guest -c "update -n"').strip().split('\n')[-1], 'update: only root may do this')
    # lists that offer nothing
    catalog(system(HERE)); ok('the same version', on('update'), f'This is PicoLinux {HERE}, the newest version.\n')
    old = HERE.replace('1.', '0.', 1); catalog(system(old)); ok('an older version', on('update'), f'This is PicoLinux {HERE}, later than the newest one in the list, {old}.\n')
    catalog(None); ok('no system in the list', on('update'), 'update: the list has no system in it, only packages\n')
    # lists that are not right
    catalog(new, 'other'); ok('signed by somebody else', on('update -y'), 'update: the signature of the list is wrong; nothing was changed\n')
    catalog(new); i = open(W + '/repo/index').read(); open(W + '/repo/index', 'w').write(i.replace('the oven', 'the 0ven')); ok('news that were changed', on('update -y'), 'update: the signature of the list is wrong; nothing was changed\n')
    open(W + '/repo/index', 'w').write(i[:len(i) // 2]); ok('half a list', on('update -y'), 'update: the signature of the list is wrong; nothing was changed\n')
    catalog(new, serial=5); ok('a list from before', on('update -y'), 'update: this list is older than the one that is here; nothing was changed\n'); ok('no system was fetched for any of them', fetched(), [])
    # a network that is not there, or goes away
    server.shutdown(); server.server_close(); o = on('update -y'); ok('no server', o.strip().split('\n')[-1], 'update: http://10.7.0.1:8088/repo/index: could not be fetched'); server = serve()
    catalog(new); how['cut'] = 700000; o = on('update -y'); ok('the connection ends in the middle', o.strip().split('\n')[-1], 'update: the new version could not be fetched; nothing was changed'); ok('and leaves nothing behind', [on('ls -A /data | grep -c update').strip(), free() > whole - 60], ['0', True])
    catalog(new); f = f'{W}/repo/{NAME}-{NEXT}.up'; b = bytearray(new); b[900000] ^= 1; open(f, 'wb').write(b); o = on('update -y'); ok('one bit is another', o.strip().split('\n')[-1], 'update: the new version is not what the list says; nothing was changed')
    os.unlink(f); ok('the file is not on the server', on('update -y').strip().split('\n')[-1], 'update: the new version could not be fetched; nothing was changed'); ok('nothing left behind', on('ls -A /data | grep -c update').strip(), '0')
    # the power goes while the file is on its way: what has come so far is no system, and the next start removes it
    subprocess.run(SSH + ['root@' + IP, 'cat > /data/.update'], input=new[:600000]); on('sync; reboot', limit=60); ok('a restart with half a file: the board is back', back())
    ok('the version from before, and no half file', on('. /etc/os-release; echo $VERSION_ID; ls -A /data | grep -c update'), f'{HERE}\n0\n')
    # room: a little too small is said before anything is fetched
    catalog(new); want = int(re.search(r'needs (\d+) KB', on('update -n'))[1]); left = fill(want - 30, want); asked.clear(); o = on('update -y')
    ok(f'{left} KB free, {want} needed: refused', 'there is not enough room on /data; nothing was changed' in o or o); ok('and nothing fetched', fetched(), [])
    left = fill(want, want + 24); ok('room: as little as it accepts', left, lambda x: want <= x < want + 24)
    # and now the real thing
    asked.clear(); t = time.time(); o = typed('update', 'y\n', 'Do not cut the power'); ok(f'y, with {left} KB free: fetched and checked', 'and it is the one in the signed list' in o and 'Do not cut the power' in o or o); ok('one file', fetched(), [f'/repo/{NAME}-{NEXT}.up'])
    ok('the board is back', back()); print(f'      {time.time() - t:.0f} s on this computer'); ok('the new version', on('. /etc/os-release; echo $VERSION_ID; update -n').split('\n')[:2], [NEXT, f'This is PicoLinux {NEXT}, the newest version.'])
    ok('files, packages and passwords stay', on(KEEP), 'keep me\na small package\n1\n'); ok('the file is gone', on('ls -A /data | grep -c update').strip(), '0'); ok('selftest', 'everything works' in on('selftest'))
    # from here with a small update. First a list whose small one begins elsewhere
    third = later(NEXT); last = system(third); catalog(last, 'secret', None, small(system(HERE), last)); o = on('update -n'); ok('a small one from another version: the whole one is offered', 'It is ' in o and 'Only what' not in o or o)
    f = small(system(HERE), last); r = subprocess.run(SSH + ['root@' + IP, 'update - '], stdin=open(f, 'rb'), capture_output=True, text=True); ok('given by hand: refused', 'this small update is for another version' in r.stderr + r.stdout or r.stderr + r.stdout)
    f = small(new, last); size = os.path.getsize(f); catalog(last, 'secret', None, f); o = on('update -n'); ok(f'a small one from this version, {size} bytes', 'Only what is different' in o or o); want = int(re.search(r'needs (\d+) KB', o)[1])
    g = [x for x in os.listdir(W + '/repo') if x.endswith('.upd')][0]; b = bytearray(open(f, 'rb').read()); b[size // 2] ^= 1; open(f'{W}/repo/{g}', 'wb').write(b); o = on('update -y'); ok('one bit is another', o.strip().split('\n')[-1], 'update: the new version is not what the list says; nothing was changed'); open(f'{W}/repo/{g}', 'wb').write(open(f, 'rb').read())
    left = fill(want, want + 60); ok(f'{left} KB free are enough', left < 400); asked.clear(); t = time.time(); o = typed('update', 'y\n', 'Do not cut the power'); ok('y: fetched and checked', 'Do not cut the power' in o or o); ok('only the small file', fetched(), ['/repo/' + g])
    ok('the board is back', back()); print(f'      {time.time() - t:.0f} s on this computer'); ok('the third version', on('. /etc/os-release; echo $VERSION_ID').strip(), third); ok('files and packages stay', on(KEEP), 'keep me\na small package\n1\n'); ok('the file is gone', on('ls -A /data | grep -c update').strip(), '0'); ok('selftest', 'everything works' in on('selftest'))
finally: subprocess.run([D + '/test/dev/dev', 'stop']); subprocess.run(['rm', '-rf', W])
print('all good' if not bad else 'SOMETHING FAILED'); sys.exit(bad)
