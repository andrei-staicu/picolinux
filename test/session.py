#!/usr/bin/env python3
"""session.py ADDRESS: sessions that stay, on a running board: connections break, somebody else takes over, an editor comes back"""
import fcntl, os, pty, re, select, struct, sys, termios, time
A = sys.argv[1]; bad = 0
SSH = ['sshpass', '-p', 'moonlight', 'ssh', '-tt', '-o', 'StrictHostKeyChecking=no', '-o', 'UserKnownHostsFile=/dev/null', '-o', 'LogLevel=ERROR', 'root@' + A]
def ok(what, good, got=''):
    global bad
    print('ok   ' + what if good else f'FAIL {what}: {got!r}', flush=True); bad |= not good
class Line:
    """one person at a terminal"""
    def __init__(s, cmd=None, rows=24, cols=80):
        s.pid, s.fd = pty.fork()
        if not s.pid: os.environ['TERM'] = 'xterm-256color'; os.execvp(SSH[0], SSH + ([cmd] if cmd else []))
        fcntl.ioctl(s.fd, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0)); s.b = ''
        if not cmd: s.wait('# ')
    def wait(s, text, t=40):	# what came up to this text, or '' when it does not come
        end = time.time() + t
        while text not in s.b and time.time() < end:
            if select.select([s.fd], [], [], .2)[0]:
                try: d = os.read(s.fd, 65536)
                except OSError: break
                if not d: break
                s.b += d.decode('utf8', 'replace')
        if text not in s.b: s.lost = s.b; s.b = ''; return ''
        i = s.b.index(text) + len(text); r, s.b = s.b[:i], s.b[i:]; return r
    def type(s, x): os.write(s.fd, x.encode())
    def run(s, cmd):	# a command and what it prints
        s.type(cmd + '; echo "<"$((40+2))">"\r'); r = s.wait('<42>'); s.wait('# '); return re.sub(r'\x1b\[[0-9;?]*[a-zA-Z]', '', r.split('">"\r')[-1])[:-4]
    def quiet(s): s.wait('\0', 1.5); s.b = ''	# lets everything come that is on its way
    def cut(s):		# the connection is gone, as when Wi-Fi is
        os.kill(s.pid, 9); os.waitpid(s.pid, 0); os.close(s.fd)
free = lambda l: int(l.run('sleep 1; free').split('Mem:')[1].split('\n')[0].split()[-1])
a = Line(); before = free(a); ok('none at first', 'no sessions' in a.run('session ls'))
a.type('session\r'); a.wait('\x1b[2J'); ok('it begins', a.wait('# ') != ''); a.run('x=kept; cd /tmp'); a.type('(sleep 6; echo ready) &\r'); a.wait('# '); a.cut(); time.sleep(8)
b = Line(); r = b.run('session ls'); ok('it stays when the connection breaks', 'main' in r and 'waiting' in r, r); print('     one session takes', before - free(b), 'KB')
b.type('session\r'); r = b.wait('ready'); ok('what was printed meanwhile is there', r != ''); b.quiet(); r = b.run('echo $x $PWD $SESSION'); ok('the same shell', 'kept /tmp main' in r, r)
ok('no session in a session', 'already' in b.run('session other'))
c = Line(rows=30, cols=100); c.type('session main\r'); c.wait('kept'); ok('somebody else takes it over', 'another terminal' in b.wait('session main]') + b.wait('over session main', 5)); b.cut(); c.quiet(); r = c.run('stty size'); ok('with the size of the new terminal', '30 100' in r, r)
c.type('\x01a'); c.type('echo go\r'); ok('Ctrl-A a is a Ctrl-A', c.wait('go\r\n') != ''); c.wait('# '); c.type('\x01d'); ok('Ctrl-A d leaves it', c.wait('goes on') != ''); c.wait('# ')
c.type('session ed nano /tmp/note\r'); c.wait('Exit'); c.type('some text'); c.wait('t'); time.sleep(1); c.type('\x01d'); c.wait('brings it back'); c.wait('# '); c.type('session ed\r'); r = c.wait('some text'); ok('an editor draws its screen again', '?1049h' in r, r[-200:]); time.sleep(1.5); c.type('\x01\x04'); c.wait('brings it back'); c.wait('# ')
c.run('session kill ed'); r = c.run('session -d job sleep 30'); ok('a command, without looking at it', 'has begun' in r, r); r = c.run('session ls'); ok('all of them', all(x in r for x in ('main', 'job ', 'sleep 30')), r)
r = c.run('screen -ls; tmux ls'); ok('screen and tmux know them', r.count('sleep 30') == 2, r); r = c.run('session -d x4 sleep 99; session -d x5 sleep 99; session -d x6 sleep 99'); ok('not more than fit, and nobody is killed for it', ('no terminal is free' in r or 'not enough memory' in r) and 'Killed' not in r, r); r = c.run('ps aux | sort | head -3; free'); ok('commands still have room', 'Mem:' in r and 'Killed' not in r, r)
c.run('tmux kill-session -t job; screen -S x4 -X quit; session kill x5'); r = c.run('session ls'); ok('they end', 'main' in r and 'ed ' not in r and 'job' not in r and 'x4' not in r, r)
c.type('tmux attach -t main\r'); c.wait('kept'); c.quiet(); c.type('exit\r'); ok('exit ends the last one', c.wait('has ended') != ''); c.wait('# ')
r = c.run("session -d big 'seq 20000; echo end; read x'"); time.sleep(3); c.type('session big\r'); r = c.wait('end\r\n'); n = [int(x) for x in re.findall(r'^(\d+)\r', r, re.M)]; ok('the last 3 KB of much', n and n[-1] == 20000 and n == list(range(n[0], 20001)), r[-100:]); c.type('\r'); c.wait('has ended'); c.wait('# ')
r = c.run('session -d nohup nohup sleep 3; sleep 1; ps aux | grep -c "[s]leep 3"; sleep 4; session ls'); ok('one that has done its work goes away', 'no sessions' in r, r); after = free(c); ok(f'the memory comes back ({before} KB, {after} KB)', after > before - 28)
c.cut()
sys.exit(bad)
