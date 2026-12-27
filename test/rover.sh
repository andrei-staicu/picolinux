#!/bin/bash
# rover.sh ADDRESS LOG: packages/rover and robot-parts on a running simulated board that was started with ROBOT=1500,800 (motors and encoders, see run.ts); LOG is its output
cd "$(dirname "$0")/.."; A=$1; bad=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: '$2' instead of '$3'"; bad=1; }; }
S="timeout 300 sshpass -p moonlight ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@$A"
$S 'mkdir -p /usr/local/share/lyne /usr/local/share/rover'; for x in packages/robot-parts/*.lyne; do $S "cat > /usr/local/share/lyne/$(basename $x)" < $x; done; $S 'cat > /usr/local/share/rover/rover.txt' < packages/rover/rover.txt; $S 'cat > /usr/local/share/rover/rover.html' < packages/rover/rover.html
printf 'import encoder\ne = encoder.start(2)\npin 22 on\nwait 40 ms\nprint encoder.count(e)\n' | $S 'cat > /tmp/e.lyne'
ok "encoder: 11241 steps, 800 ns each, there and back" "$($S 'picolyne /tmp/e.lyne')" 8773
$S 'cat > /tmp/rover.lyne; free | grep Mem; picolyne -o /tmp/rover /tmp/rover.lyne; ls -l /tmp/rover; nohup /tmp/rover > /tmp/rover.log 2>&1 & sleep 1; cat /tmp/rover.log; free | grep Mem' < packages/rover/rover.lyne
python3 - $A $2 "$S" <<'P'; bad=$((bad + $?))
import http.client, json, re, socket, subprocess, sys, time, math
addr, log, ssh = sys.argv[1:]; bad = 0
def ok(what, good, more=''):
    global bad; bad |= not good; print(('ok   ' if good else 'FAIL ') + what, more)
def robot(): return [(float(a), int(b), int(c), int(d), int(e)) for a, b, c, d, e in re.findall(r'\[robot ([\d.]+) (-?\d+) (-?\d+) at (-?\d+) (-?\d+)\]', open(log, errors='replace').read())]
class Line:
    def __init__(s): s.s = socket.create_connection((addr, 7300), 20); s.s.settimeout(.02); s.b = ''; s.all = []; s.s.sendall(b'\n')
    def look(s):
        try: s.b += s.s.recv(4096).decode()
        except TimeoutError: pass
        *l, s.b = s.b.split('\n')
        for x in l:
            f = x.split()
            if len(f) == 5 and re.match(r'-?\d', f[0]): s.all.append([float(v) for v in f])
            else: print('     >', x)
    def drive(s, what, lines):      # says it again for each line of odometry until so many came: the simulated board is slower than the clock here
        n = len(s.all); end = time.time() + 400; m = -1
        while len(s.all) < n + lines and time.time() < end:
            if what and len(s.all) != m: m = len(s.all); s.s.sendall((what + '\n').encode())
            s.look()
        return s.all[n:]
    def rest(s):                    # until the wheels have rolled out: the last line, and the counts then
        while True:
            a = s.drive('', 4)
            if not a or all(l[:3] == a[-1][:3] and l[3] == 0 for l in a): return s.all[-1], robot()[-1]
def stands(limit=300):               # waits until the motors get nothing: the time of the board when that was
    end = time.time() + limit
    while time.time() < end:
        r = robot()
        if r and r[-1][1] == r[-1][2] == 0: return r[-1]
        time.sleep(.2)
    return None
M = math.pi * .065 / 1320
c = Line(); a = c.drive('0.1 0', 16); v = [l[3] for l in a[-6:]]
ok('0.1 m/s', all(abs(x - .1) < .012 for x in v), f'{min(v)} to {max(v)}')
t = len(c.all); r = stands(); o, n = c.rest()
ok('silence: it stops', r is not None and abs(o[3]) < .02, f'{len(c.all) - t} lines later at the latest')
ok('odometry, straight on', abs(o[0] - (n[3] + n[4]) / 2 * M) < .004, f'{o} from {n[3]} {n[4]} counts')
a = c.drive('0.05 1', 16); w = [l[4] for l in a[-6:]]; ok('a curve, 1 radian/s', all(abs(x - 1) < .15 for x in w), f'{min(w)} to {max(w)}')
a = c.drive('5 0', 15); ok('too fast: as fast as it can', .2 < a[-1][3] < .24, a[-1][3])
c.s.sendall(b'stop\n'); r = stands(); ok('stop', r is not None); c.s.sendall(b'fast please\n0.1\n0.1 x\n0.1 x y\n'); o, n = c.rest()
h = (n[4] - n[3]) * M / .16; ok('odometry, direction', abs(math.remainder(o[2] - h, 2 * math.pi)) < .03, f'{o[2]} and {math.remainder(h, 2 * math.pi):.3f}')
c.s.sendall(b'reset\n'); c.rest(); ok('reset', max(map(abs, c.all[-1][:3])) < .003, c.all[-1])
c.drive('0.1 0', 8); c.s.close(); r = stands(); ok('the driver hangs up: it stops', r is not None)
# the page: what a browser asks
import urllib.request, urllib.error
def ask(what, head={}, data=None):
    try: return urllib.request.urlopen(urllib.request.Request(f'http://{addr}:7300/{what}', data, head), timeout=200).read().decode()
    except urllib.error.HTTPError as e: return e.code
    except OSError: return 'closed'
X = {'X-Rover': '1'}; ok('the page', ask('') == open('packages/rover/rover.html').read()); a = json.loads(ask('look', X)); ok('look', len(a) == 7 and a[5:] == [.23, .16], a)
while json.loads(ask('look', X))[3]: pass
time.sleep(5); b = robot()[-1]; w = [ask('go?0.1,0', {'Origin': 'http://elsewhere'}), ask('go?0.1,0', {'Content-Type': 'text/plain'}, b'0.1 0\n0.1 0\n')]; time.sleep(10); ok('a page from elsewhere cannot drive', w == [404, 'closed'] and robot()[-1][3:] == b[3:], w)
k = http.client.HTTPConnection(addr, 7300, timeout=200)
def go(what): k.request('GET', what, headers=X); return json.loads(k.getresponse().read())
a = [go('/go?0.1,0') for _ in range(40)]; ok('the page drives, on one connection', a[-1][3] > .05, a[-1]); go('/stop'); ok('and stops', stands() is not None); k.close()
def killed(how):
    c = Line(); c.drive('-0.1 0', 8); subprocess.run(ssh.split() + ['date +%s > /dev/null; ' + how]); c.s.close(); r = robot(); s = stands(); ok(how + ' while it drives: it stops', s is not None, s)
killed('killall -9 rover'); subprocess.run(ssh.split() + ['nohup /tmp/rover > /tmp/rover.log 2>&1 & sleep 2']); killed('killall rover')
sys.exit(bad)
P
# the program between two pipes, as with ros; what it is told comes from a file that is written slowly
$S 'mkfifo /tmp/in; (for i in $(seq 12); do echo "/cmd_vel 0.1 0"; sleep 0.1; done; echo "/cmd_vel 0 0") > /tmp/in & /tmp/rover --ros < /tmp/in > /tmp/out; echo ended; sed -n "3p;\$p" /tmp/out; /tmp/rover --pipe < /dev/null; echo ended' > /tmp/pipe.$$; cat /tmp/pipe.$$
ok "ros: names before the lines, it moves, and it ends with its input" "$(awk '/^\/odom / && NF == 6 { n++; x = $2 } /^ended/ { e++ } END { print n, (x > 0.03), e }' /tmp/pipe.$$)" "2 1 2"; rm /tmp/pipe.$$
$S 'cat /tmp/rover.log; free | grep Mem; rm -r /tmp/rover* /tmp/e.lyne /usr/local/share/rover /usr/local/share/lyne'; [ $bad = 0 ]
