#!/usr/bin/env python3
"""Small scripts for the shell and the text tools, from cases.txt.
cases.py script [0|1]  one script that runs them all or one half, for the board; cases.out has the right answers
cases.py compare RUN   runs each with `RUN -c TEXT` and with bash, and shows what differs (see pc.sh)"""
import base64, os, re, shutil, subprocess, sys
D = os.path.dirname(os.path.abspath(__file__)); src = open(D + '/cases.txt').read().split('\n'); cases = []; i = 0
while i < len(src):			# a case is a line, with its here documents and open quotes
    block = [src[i]]; i += 1
    if not block[0].strip(): continue
    ends = re.findall(r"<<-?'?([A-Z]\w*)'?", block[0])
    for e in ends:
        while i < len(src) and block[-1].strip() != e or block[-1] is block[0]: block.append(src[i]); i += 1
    if block[0].count('"') % 2 and not ends and "'" not in block[0]:
        while i < len(src):
            block.append(src[i]); i += 1
            if block[-1].count('"') % 2: break
    cases.append('\n'.join(block))
if sys.argv[1] == 'script':
    print("echo r:x:y:z > /etc/passwd2; cd /tmp")
    half = sys.argv[2:]		# 0 or 1: only that half, for the script lies in the board's memory twice, as a file and in the shell
    for n, c in enumerate(cases):
        if half and (n >= len(cases) // 2) != (half[0] == '1'): continue
        b = base64.b64encode((c + '\n').encode()).decode()
        print(f"echo '=== {n}'; rm -rf w; mkdir w; cd w; printf 'one\\ntwo\\n' > t1; : > ../c")
        for k in range(0, len(b), 600): print(f"echo {b[k:k + 600]} >> ../c")
        print("base64 -d ../c > ../d; sh ../d 2>/dev/null; echo rc $?; cd /tmp")
    print("rm -rf w c d /etc/passwd2"); sys.exit()
R = os.path.dirname(os.path.abspath(sys.argv[2])) + '/r'; W = R + '/tmp/w'; bad = 0
def run(cmd, text):
    shutil.rmtree(W, ignore_errors=True); os.makedirs(W); open(W + '/t1', 'w').write('one\ntwo\n')
    for f in (R + '/etc/passwd2', '/etc/passwd2'): open(f, 'w').write('r:x:y:z\n')
    try: r = subprocess.run([*cmd, '-c', text], capture_output=True, timeout=20, env=dict(HOME='/root', PATH='/usr/local/bin:/usr/bin:/bin', LC_ALL='C'))
    except subprocess.TimeoutExpired: return 'took too long', -1, ''
    return r.stdout.decode('latin1'), r.returncode, r.stderr.decode('latin1')
for c in cases:
    a = run([sys.argv[2]], 'cd /tmp/w\n' + c); b = run(['bash'], f'cd {W}\n' + c)
    if a[:2] != b[:2]: bad += 1; print(f'--- {c}\nours {a[1]} {a[0]!r} {a[2]!r}\nbash {b[1]} {b[0]!r}')
print(len(cases), 'cases,', bad, 'differ')
