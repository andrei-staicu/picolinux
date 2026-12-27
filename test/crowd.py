"""Six people who all send and get data, again and again: crowd.py ADDRESS [ROUNDS] [PASSWORD]. Also people who type while their program does not listen."""
import os, subprocess, sys, threading, time
ip = sys.argv[1]; rounds = int(sys.argv[2]) if len(sys.argv) > 2 else 6; pw = sys.argv[3] if len(sys.argv) > 3 else 'moonlight'; bad = 0
C = ['sshpass', '-p', pw, 'ssh', '-o', 'StrictHostKeyChecking=no', '-o', 'UserKnownHostsFile=/dev/null', '-o', 'LogLevel=ERROR', '-o', 'ConnectTimeout=90', 'root@' + ip]
def run(cmd, data, out, i):
    try: p = subprocess.run(C + [cmd], input=data, capture_output=True, timeout=200); out[i] = p.stdout == data and not p.returncode or p.stderr.decode()[:60] or 'wrong data'
    except subprocess.TimeoutExpired: out[i] = 'no end'
def all_(n, what, size=30000):
    global bad; d = [os.urandom(size) for _ in range(n)]; o = [None] * n; t = time.time(); th = [threading.Thread(target=run, args=('cat' if i % 2 else 'cat | cat', d[i], o, i)) for i in range(n)]
    [x.start() for x in th]; [x.join() for x in th]; good = all(x is True for x in o); bad += not good; print('ok   ' if good else 'FAIL ', what, '%.0f s' % (time.time() - t), '' if good else o, flush=True)
for r in range(rounds): all_(6, 'round %d, six at once' % (r + 1))
deaf = [subprocess.Popen(C + ['sleep 300'], stdin=subprocess.PIPE) for _ in range(3)]; time.sleep(8)
def drip(p):
    try:
        for _ in range(400): p.stdin.write(b'x' * 7); p.stdin.flush(); time.sleep(.02)
    except OSError: pass
[threading.Thread(target=drip, args=(p,), daemon=True).start() for p in deaf]; time.sleep(12); all_(1, 'beside three whose programs do not listen', 10000)
for p in deaf: subprocess.run(['pkill', '-KILL', '-P', str(p.pid)]); p.kill()
sys.exit(bad > 0)
