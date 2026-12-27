"""Broken pages: python3 test/web/fuzz.py DIR/run.sh [COUNT] [SEED]. WebLyne must end by itself and print no control characters."""
import sys, random, subprocess, os
run = sys.argv[1]; n = int(sys.argv[2]) if len(sys.argv) > 2 else 200; r = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 1); root = os.path.dirname(run) + '/r/root/fz/'; os.makedirs(root, exist_ok=True)
seed = open(os.path.dirname(os.path.abspath(__file__)) + '/page.html', 'rb').read(); bits = [b'<', b'>', b'"', b"'", b'&', b'&#', b'&#x1b;', b';', b'<!--', b'-->', b'<pre>', b'</ul>', b'<ul>'*9, b'<li>', b'<table>', b'<td>', b'\x1b[2J', b'\xc2\x9b', b'\xff', b'\xf0\x9f', b'\x01\x41\x41', b'\x10\x7f\x7f', b'\x05', b'<form>', b'<input>', b'<input name=a value=', b'<select>', b'<option>', b'<a href=', b'</script', b'<script>', b'<textarea>', b'<base href=http://x/y/z?q>', b'<a href=/../../..>', b'x'*3000, b'<a href="' + b'%'*700 + b'">', b'<blockquote>'*12, b'\0', b' '*500]
bad = 0
for k in range(0, n, 20):
    for i in range(20):
        d = bytearray(seed)
        for _ in range(r.randrange(1, 30)):
            p = r.randrange(len(d) + 1); q = r.random()
            if q < .5: d[p:p] = r.choice(bits)
            elif q < .7: del d[p:p + r.randrange(1, 60)]
            elif q < .9 and p < len(d): d[p] = r.randrange(256)
            else: a = r.randrange(len(d) + 1); d[p:p] = d[a:a + r.randrange(300)]
        open(root + '%d.html' % i, 'wb').write(d * r.choice([1, 1, 1, 60]))
    p = subprocess.run([run, '-c', 'cd /root/fz; for i in $(seq 0 19); do timeout 20 weblyne -d $i.html 2>&1; echo "rc $?"; done'], capture_output=True); o = p.stdout
    rc = [l for l in o.split(b'\n') if l.startswith(b'rc ')]; ctl = [c for c in o if (c < 32 and c != 10) or c == 127]
    if any(l not in (b'rc 0', b'rc 1') for l in rc) or len(rc) != 20 or ctl or b'\xc2\x9b' in o: bad += 1; print('BAD at', k, rc, ctl[:5], p.stderr[-300:]); os.system('cp -r %s /tmp/fz.%d' % (root, k))
print(n, 'pages, bad groups:', bad); sys.exit(bad > 0)
