#!/usr/bin/env python3
"""Makes a package repository for `pkg`: a folder of files that any web server can offer.

  mkrepo.py key SECRETFILE                     makes a key pair; prints the public half for /etc/pkg.conf
  mkrepo.py sign SECRETFILE FILE.up ..         signs systems that are given by hand: a board with this key in /etc/pkg.conf
                                               takes only signed ones (`build` signs them, too)
  mkrepo.py build RECIPES OUT SECRETFILE [SYSTEM.up SMALL.upd ..]   with - for SECRETFILE the list stays without a signature, for
                                               tools/sign.py index on the computer that has the key
                                               packs every recipe and signs the list; build/picolinux.up is the system
                                               itself, which `pkg upgrade` then offers (with "desktop" in its name: to
                                               boards that have the desktop). With - it goes in as it is: the
                                               signed list has its sum. The list also gets the news of the last
                                               three versions, from user/share/news.txt, for `update` to show.
                                               A small update (tools/mkdelta.py) is taken by a board that has
                                               exactly the version it begins from

RECIPES has one folder per package, named like it, with a file `pkg.txt`:

  version 1.0                 compared number by number: 1.10 is later than 1.9
  text What it does, in one line
  needs other-package         optional; several are separated by spaces
  system 1.7                  optional: the oldest PicoLinux it works on
  bin life.c                  a program for /usr/local/bin: C, C++ and Rust are compiled with kit/picobuild;
                              .lyne and .sh become commands that start from their source; the rest is copied
  bin tool.sh as tool-name    the same under another name
  file page.html share/life/page.html      any file, to /usr/local/share/life/page.html
  kind game                   the page of the store it is on: game, ai, robot, web, home, tool
  start life                  what the store runs when somebody opens it; leave it out for something that is no program
  about More about it         a few sentences for the store, in ASCII

Whoever has SECRETFILE can put programs on every board that trusts the key. Keep it off the web server and out
of git. Needs the Python package cryptography."""
import gzip, hashlib, io, os, re, subprocess, sys, tarfile, tempfile, time
from cryptography.hazmat.primitives import serialization as ser
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
KIT = os.path.join(os.path.dirname(os.path.realpath(__file__)), '..', 'kit', 'picobuild')
START = {'.lyne': b'#!/bin/picolyne\n', '.sh': b'#!/bin/sh\n'}

def stop(m): sys.exit('mkrepo: ' + m)
def public(k): return k.public_key().public_bytes(ser.Encoding.Raw, ser.PublicFormat.Raw).hex()
def secret(path): return Ed25519PrivateKey.from_private_bytes(bytes.fromhex(open(path).read().strip()))

def program(path):
    ext = os.path.splitext(path)[1]
    if ext in ('.c', '.cpp', '.cc', '.rs'):
        with tempfile.TemporaryDirectory() as t:
            if subprocess.run([sys.executable, KIT, path, '-o', t + '/x']).returncode: stop(f'{path} does not compile')
            return open(t + '/x', 'rb').read()
    d = open(path, 'rb').read()
    return d if ext not in START or d[:2] == b'#!' else START[ext] + d

def whole(d, name):
    if d[:8] not in (b'PICOUP01', b'PICODL01') or hashlib.sha256(d[72:]).digest() != d[40:72]: stop(name + ' is no system for `update`')
def signed(d, key, name):   # see user/update.c: a tail with a signature for the head without its sum, and for the sum of the rest
    whole(d, name)
    body = d[72:-72] if d[-72:-64] == b'PICOSIG1' else d[72:]
    body += b'PICOSIG1' + key.sign(d[:40] + hashlib.sha256(body).digest()); return d[:40] + hashlib.sha256(body).digest() + body

def recipe(folder):
    r = {'name': os.path.basename(folder), 'version': '', 'text': '', 'needs': '', 'system': '1.7', 'kind': 'tool', 'start': '', 'about': ''}; files = []; newest = os.stat(folder + '/pkg.txt').st_mtime
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._+-]{0,30}', r['name']): stop(f'{r["name"]}: names have letters, digits and -+._')
    for l in open(folder + '/pkg.txt', encoding='utf-8'):
        k, _, v = l.strip().partition(' '); v = v.strip()
        if not k or k[0] == '#': continue
        if k in r and k != 'name': r[k] = ' '.join(re.split(r'[ ,]+', v)) if k == 'needs' else v
        elif k == 'bin': s, _, n = v.partition(' as '); files.append(('bin/' + (n.strip() or os.path.splitext(os.path.basename(s))[0]), folder + '/' + s, True))
        elif k == 'file': s, d = v.split(); files.append((d.removeprefix('/usr/local/').lstrip('/'), folder + '/' + s, False))
        else: stop(f'{folder}/pkg.txt: {l.strip()}')
    if not re.fullmatch(r'[0-9][A-Za-z0-9.+-]*', r['version']) or not r['text'] or '|' in r['text'] + r['needs']: stop(f'{folder}/pkg.txt needs a version and a text, without "|"')
    if not files: stop(f'{folder}: no files')
    if r['kind'] not in ('game', 'ai', 'robot', 'web', 'home', 'tool') or '|' in r['start'] + r['about'] or not (r['text'] + r['about'] + r['start']).isascii(): stop(f'{folder}/pkg.txt: kind, start or about')
    out = io.BytesIO(); t = tarfile.open(fileobj=out, mode='w', format=tarfile.GNU_FORMAT)
    def add(name, data, mode, when):
        if '..' in name.split('/') or len(name) > 150: stop(f'{folder}: {name}')
        i = tarfile.TarInfo(name); i.size = len(data); i.mode = mode; i.mtime = int(when); t.addfile(i, io.BytesIO(data))
    add('.pkg', f'{r["name"]} {r["version"]} {r["needs"]}'.rstrip().encode() + b'\n' + r['text'].encode() + b'\n', 0o644, newest)
    for dest, src, run in sorted(files):
        add(dest, program(src) if run else open(src, 'rb').read(), 0o755 if run or os.access(src, os.X_OK) else 0o644, os.stat(src).st_mtime)
    t.close(); return r, gzip.compress(out.getvalue(), 9, mtime=0)

def news(most=3):
    out = []; v = ''; seen = 0
    for l in open(os.environ.get('NEWS') or os.path.join(os.path.dirname(KIT), '..', 'user', 'share', 'news.txt'), encoding='utf-8'):
        if l[0] == '=': v = l[1:].strip(); seen += 1
        elif l[:2] == '- ' and seen <= most: l.isascii() or stop('news.txt has to be ASCII: ' + l); out.append(f'#news {v} {l[2:].strip()}\n')
    return out

def build(recipes, out, keyfile, *systems):
    key = None if keyfile == '-' else secret(keyfile); os.makedirs(out, exist_ok=True); lines = []; known = set()
    for n in sorted(os.listdir(recipes)):
        if not os.path.exists(f'{recipes}/{n}/pkg.txt'): continue
        r, d = recipe(f'{recipes}/{n}'); f = f'{n}-{r["version"]}.tgz'; known.add(n)
        if os.path.exists(f'{out}/{f}') and open(f'{out}/{f}', 'rb').read() != d: print(f'  {f} has changed; give it a new version, or boards that have it will not take it')
        open(f'{out}/{f}', 'wb').write(d); lines.append((r, len(d), hashlib.sha256(d).hexdigest())); print(f'  {f}: {len(d)} bytes')
    for r, _, _ in lines:
        for x in r['needs'].split(): x in known or stop(f'{r["name"]} needs {x}, which is not here')
    small = []
    for s in systems:
        d = open(s, 'rb').read(); whole(d, s); d = signed(d, key, s) if key else d; v = d[8:24].rstrip(b'\0').decode(); n = 'picolinux-desktop' if 'desktop' in os.path.basename(s) else 'picolinux'
        if d[:8] == b'PICODL01': f = f'{n}-{d[36:40][::-1].hex()}-{v}.upd'; open(f'{out}/{f}', 'wb').write(d); print(f'  {f}: {len(d)} bytes'); small.append(f'#small {n} {d[36:40][::-1].hex()} {v} {len(d)} {hashlib.sha256(d).hexdigest()}\n'); continue
        open(f'{out}/{n}-{v}.up', 'wb').write(d); print(f'  {n}-{v}.up: {len(d)} bytes')
        lines.append(({'name': n, 'version': v, 'system': '1.12.1', 'needs': '', 'text': 'The system itself: pkg upgrade'}, len(d), hashlib.sha256(d).hexdigest()))
    b = ''.join([f'#picolinux packages\n#serial {int(time.time())}\n'] + (news() if systems else []) + small + ['|'.join([r['name'], r['version'], str(n), h, r['system'], r['needs'], r['text'], r.get('kind', ''), r.get('start', ''), r.get('about', '')]) + '\n' for r, n, h in lines]).encode()
    for l in b.split(b'\n'): len(l) < 511 or stop('too long for a board, shorten its `about`: ' + l.decode())
    if not key: open(out + '/index.unsigned', 'wb').write(b); print(f'{len(lines)} packages in {out}; sign the list: tools/sign.py index {out}/index.unsigned {out}/index'); return
    open(out + '/index.new', 'wb').write(b + b'signature ' + key.sign(b).hex().encode() + b'\n'); os.replace(out + '/index.new', out + '/index')
    print(f'{len(lines)} packages in {out}\nfor /etc/pkg.conf:\n  repo https://ADDRESS/OF/THIS/FOLDER\n  key {public(key)}')

if len(sys.argv) == 3 and sys.argv[1] == 'key':
    if os.path.exists(sys.argv[2]): stop(sys.argv[2] + ' exists already')
    k = Ed25519PrivateKey.generate(); fd = os.open(sys.argv[2], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    os.write(fd, k.private_bytes(ser.Encoding.Raw, ser.PrivateFormat.Raw, ser.NoEncryption()).hex().encode() + b'\n'); print('key ' + public(k))
elif len(sys.argv) >= 4 and sys.argv[1] == 'sign':
    for f in sys.argv[3:]: d = signed(open(f, 'rb').read(), secret(sys.argv[2]), f); open(f + '.new', 'wb').write(d); os.replace(f + '.new', f); print(f'{f}: signed, {len(d)} bytes')
elif len(sys.argv) >= 5 and sys.argv[1] == 'build': build(*sys.argv[2:])
else: sys.exit(__doc__)
