#!/usr/bin/env python3
"""Many people at once: users.py ADDRESS [PASSWORD]. Real OpenSSH clients, each with data of its own, one that does not listen,
one too many, clients that vanish; how long a key takes to come back; and whether the memory is all there afterwards."""
import os, re, select, signal, statistics, subprocess, sys, threading, time
ip = sys.argv[1]; pw = sys.argv[2] if len(sys.argv) > 2 else 'moonlight'; bad = 0
OPT = ['-o', 'StrictHostKeyChecking=no', '-o', 'UserKnownHostsFile=/dev/null', '-o', 'LogLevel=ERROR', '-o', 'ConnectTimeout=90', '-o', 'NumberOfPasswordPrompts=1']
def ssh(cmd, *more, **k): return subprocess.Popen(['sshpass', '-p', pw, 'ssh', *OPT, *more, 'root@' + ip, *([cmd] if cmd else [])], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **k)
def run(cmd, data=b'', t=180): p = ssh(cmd); o, e = p.communicate(data, t); return o, e.decode(), p.returncode
def ok(name, good, more=''):
    global bad; bad += not good; print('ok   ' if good else 'FAIL ', name, more, flush=True)
def free(settle=0):
    best = 0
    for _ in range(1 + settle): time.sleep(2 if settle else 0); best = max(best, int(run('free')[0].split(b'\n')[1].split()[3]))
    return best
def reads(p, until, t=60):
    o = b''; e = time.time() + t
    while until not in o and time.time() < e:
        if select.select([p.stdout], [], [], .2)[0]:
            d = os.read(p.stdout.fileno(), 4096)
            if not d: break
            o += d
    return o
run('true'); print('free with nobody else:', free(3), 'KB')
p = [ssh('', '-tt') for _ in range(6)]; [reads(x, b'# ') for x in p]
for x in p: x.stdin.write(b'exit\r'); x.stdin.flush(); x.wait(60)
start = free(3); print('and after the first six (the kernel keeps a little for the next time):', start, 'KB')
# how long a key takes, with 1, 2, 4, 6 people at the prompt; all of them type
for n in (1, 2, 4, 6):
    p = [ssh('', '-tt') for _ in range(n)]
    for x in p: reads(x, b'# ')
    took = []; time.sleep(1)
    def types(x, i):
        for k in range(20):
            c = b'abcdefghijklmnopqrst'[k:k + 1]; t = time.time(); x.stdin.write(c); x.stdin.flush(); reads(x, c, 20); took.append((time.time() - t) * 1000); time.sleep(.15)
    th = [threading.Thread(target=types, args=(x, i)) for i, x in enumerate(p)]; [t.start() for t in th]; [t.join() for t in th]
    p[0].stdin.write(b'\025free\r'); p[0].stdin.flush(); left = re.search(rb'Mem: +\d+ +\d+ +(\d+)', reads(p[0], b'Swap'))
    took.sort(); print(f'{n} at the prompt: a key comes back after {statistics.median(took):.0f} ms, at worst {took[-1]:.0f} ms; {left and left[1].decode()} KB free'); 
    for x in p: x.stdin.write(b'\025exit\r'); x.stdin.flush()
    ok(f'{n} leave', all(x.wait(60) is not None for x in p))
# everybody sends and gets data of his own
for n in (2, 4, 6):
    size = 60000; data = [os.urandom(size) for _ in range(n)]; back = [None] * n; t = time.time()
    def go(i): back[i] = run('cat' if i % 2 else 'cat | cat', data[i], 400)
    th = [threading.Thread(target=go, args=(i,)) for i in range(n)]; [x.start() for x in th]; [x.join() for x in th]; t = time.time() - t
    ok(f'{n} at once, {size} bytes there and back', all(b[0] == d and b[2] == 0 for b, d in zip(back, data)), f'{n * size / t / 1024:.1f} KB/s together ' + ' '.join(b[1].strip() for b in back if b[1]))
# some stop listening in the middle of a flood: the others go on
deaf = [ssh('yes') for _ in range(3)]
for x in deaf: reads(x, b'y'); os.kill(x.pid, signal.SIGSTOP); subprocess.run(['pkill', '-STOP', '-P', str(x.pid)])
time.sleep(3); d = os.urandom(20000); t = time.time(); o = run('cat', d, 120); ok('three that do not listen stop nobody', o[0] == d, f'{20 / (time.time() - t):.1f} KB/s ' + o[1])
# one that sends but whose program does not read
def flood(p):
    try: p.stdin.write(bytes(200000))
    except OSError: pass
stuck = ssh('sleep 100'); threading.Thread(target=flood, args=(stuck,), daemon=True).start(); time.sleep(2); o = run('cat', d, 120); ok('nor does one whose program does not read', o[0] == d, o[1])
for x in deaf + [stuck]: subprocess.run(['pkill', '-KILL', '-P', str(x.pid)]); x.kill()
time.sleep(6)
# one too many hears why
p = [ssh('echo in; cat') for _ in range(6)]; [reads(x, b'in') for x in p]; o = run('true'); ok('the seventh is told why', 'all 6 sessions are in use' in o[1], o[1].strip())
for x in p: x.stdin.close()
[x.wait(60) for x in p]
# no memory: refused, and nothing breaks
p = ssh('for i in 1 2 3 4 5 6 7 8 9; do dd if=/dev/zero of=/tmp/fill$i bs=4k count=9$i 2>/dev/null; done; until free 2>/dev/null; do sleep 1; done; cat; rm /tmp/fill*'); left = int(re.search(rb'Mem: +\d+ +\d+ +(\d+)', reads(p, b'Swap'))[1]); o = run('echo in'); ok(f'{left} KB left: ' + ('told why' if o[1] else 'served'), 'not enough memory' in o[1] if o[1] else o[0] == b'in\n', (o[0] + o[1].encode()).decode().strip()); p.stdin.close(); p.wait(60)
# people who vanish without a word, and who never log in
p = [ssh('sleep 1000') for _ in range(6)]; time.sleep(15); [subprocess.run(['pkill', '-KILL', '-P', str(x.pid)]) for x in p]; time.sleep(5); ok('six vanish: their programs are gone', run('ps | grep -c "[s]leep 1000"')[0].strip() == b'0')
end = max(free(5 if i == 0 else 3) for i in range(6)); ok('all memory is back', end >= start - 4, f'{start} KB before, {end} KB after')
if end < start - 4: print(run('ps aux; ls -l /tmp; wifi | tail -1; dmesg | tail -5; cat /proc/buddyinfo')[0].decode())
sys.exit(bool(bad))
