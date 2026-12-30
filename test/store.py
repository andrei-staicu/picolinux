#!/usr/bin/env python3
"""The store with keys and mouse, in a fresh chroot of test/pc.sh, with a wget that copies: store.py ROOT RUN.sh"""
import fcntl, os, pty, re, select, struct, subprocess, sys, tempfile, termios, time
import pyte
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); R, RUN = sys.argv[1:3]; W = tempfile.mkdtemp(); P = R + '/tmp/repo'; bad = 0
os.makedirs(P, exist_ok=True); open(R + '/data/local/bin/wget', 'w').write('#!/bin/sh\nexec cp "/tmp/repo/${4#*/repo/}" "$3"\n'); os.chmod(R + '/data/local/bin/wget', 0o755)
for name, kind, start, text in (('hello', 'game', 'hello', 'echo hello from a package'), ('part', 'robot', '', 'echo part'), ('zoo', 'tool', 'zoo', 'echo zoo')):
    os.makedirs(f'{W}/in/{name}'); open(f'{W}/in/{name}/{name}.sh', 'w').write(text + '\n')
    open(f'{W}/in/{name}/pkg.txt', 'w').write(f'version 1.0\ntext About {name}\nkind {kind}\n' + (f'start {start}\n' if start else '') + f'about More about {name}, in a few words.\nbin {name}.sh\n')
tool = lambda *a: subprocess.run([sys.executable, *a], check=True, capture_output=True, text=True).stdout
key = tool(D + '/tools/sign.py', 'key', W + '/secret'); tool(D + '/tools/mkrepo.py', 'build', W + '/in', P, '-'); tool(D + '/tools/sign.py', 'index', P + '/index.unsigned', P + '/index', W + '/secret')
# the list of the project itself, without a word in /etc/pkg.conf
os.makedirs(R + '/usr/share', exist_ok=True); open(R + '/usr/share/pkg.conf', 'w').write('repo http://x/repo\n' + key); open(R + '/etc/pkg.conf', 'w').write('# nothing here\n')
class Term:
    def __init__(self, cmd, w=100, h=30):
        self.screen = pyte.Screen(w, h); self.stream = pyte.ByteStream(self.screen); self.pid, self.fd = pty.fork()
        if not self.pid: os.execv(RUN, [RUN, '-c', f'sleep 0.3; {cmd}'])
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack('4H', h, w, 0, 0))
    def text(self): return '\n'.join(self.screen.display)
    def send(self, keys, until, what, gone=False, limit=15):
        global bad
        if keys: os.write(self.fd, keys.encode())
        end = time.time() + limit
        while time.time() < end:
            if select.select([self.fd], [], [], .2)[0]:
                try: self.stream.feed(os.read(self.fd, 4096))
                except OSError: break
            elif (until in self.text()) != gone: print('ok   ', what); return
        bad = 1; print('FAIL ', what); print(self.text())
    def ends(self):
        global bad
        os.write(self.fd, b'q'); end = time.time() + 5; pid = 0
        while not pid and time.time() < end:
            if select.select([self.fd], [], [], .1)[0]:
                try: os.read(self.fd, 4096)
                except OSError: pass
            pid = os.waitpid(self.pid, os.WNOHANG)[0]
        print('ok   ' if pid else 'FAIL ', 'q ends'); bad |= not pid
    def click(self, word): y = next(i for i, l in enumerate(self.screen.display) if word in l); x = self.screen.display[y].index(word); return f'\x1b[<0;{x+2};{y+1}M\x1b[<0;{x+2};{y+1}m'
t = Term('store')
t.send('', 'About zoo', 'the list comes by itself, from the address in /usr/share/pkg.conf')
t.send('', 'More about hello', 'details of the first one'); t.send('j', 'More about part', 'down'); t.send(t.click('Games'), 'About zoo', 'a click on a page', gone=True)
t.send(t.click('  Install  '), 'Open', 'a click on Install'); t.send('\r', 'hello from a package', 'Enter opens it'); t.send('\n', 'More about hello', 'and back')
t.send('d', '? y or n', 'd asks'); t.send('n', 'installed', 'n leaves it'); t.send('d', '? y or n', 'd asks again'); t.send('y', 'Install ', 'y removes it')
t.send('/zo', 'zo', 'find'); t.send('\r', 'More about', 'find ends'); t.send('\x1b', 'Games', 'Esc shows all again'); t.ends()
t = Term('store part', 50, 20); t.send('', 'More about part', 'one by name, on a narrow terminal'); t.send('i', 'installed', 'i installs'); t.send('o', 'used by other', 'nothing to open'); t.send('q', 'part', 'back to the list'); t.ends()
o = subprocess.run([RUN, '-c', 'pkg list; echo | store'], capture_output=True, text=True); o = o.stdout + o.stderr
for w in ('part ', 'needs a terminal'): print('ok   ' if w in o else 'FAIL ', 'words:', w); bad |= w not in o
sys.exit(bad)
