#!/usr/bin/env python3
"""Types into the shell of test/pc.sh through a terminal, as a person does, and looks at the screen: keys.py RUN.sh"""
import os, pty, select, sys, time
run = sys.argv[1]; bad = 0
def session(keys, wait=.25):
    pid, fd = pty.fork()
    if not pid: os.environ['TERM'] = 'xterm'; os.execv(run, [run])
    def read(t):
        o = b''
        while select.select([fd], [], [], t)[0]:
            try: d = os.read(fd, 4096)
            except OSError: break
            if not d: break
            if b'\033[6n' in d: os.write(fd, b'\033[24;80R')
            o += d
        return o
    read(1); os.write(fd, b'cd /tmp; mkdir -p kd kdx/sub; echo t > kfile\r'); read(.4); out = b''
    for k in keys: os.write(fd, k.encode()); out += read(wait)
    os.write(fd, b'\003exit\r'); read(.2); os.close(fd); os.waitpid(pid, 0); return out.decode('utf8', 'replace')
def ok(name, keys, *want):
    global bad; o = session(keys); miss = [w for w in want if w not in o]
    print('ok   ' if not miss else 'FAIL ', name, '' if not miss else f'{miss} not in {o!r}'); bad |= bool(miss)
ok('a command', ['echo A; whoa', '\t', '\r'], 'root')
ok('a file', ['cat kf', '\t', '\r'], 'cat kfile', '\nt\r\n')
ok('only directories after cd', ['cd k', '\t', '\t'], 'kd', 'kdx')
ok('words of a command', ['wifi sc', '\t'], 'wifi scan ')
ok('all words of a command', ['wifi ', '\t', '\t'], 'scan', 'join', 'forget')
ok('words behind a NAME', ['service x res', '\t'], 'service x restart ')
ok('a variable', ['echo $HOM', '\t', '\r'], '$HOME', '\n/root')
ok('commands after man', ['man selft', '\t'], 'man selftest ')
ok('history', ['echo one\r', '\x1b[A', '\x1b[D2\r'], 'on2e')
ok('Ctrl-R', ['echo first\r', 'echo second\r', '\x12fir', '\r'], "(reverse-i-search)`fir': echo first")
ok('man in the pager', ['man tar\r', 'q'], 'DESCRIPTION', 'makes an archive')
ok('top by memory', ['top\r', 'M', 'q'], 'Tasks:')
sys.exit(bad)
