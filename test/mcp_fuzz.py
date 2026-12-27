#!/usr/bin/env python3
"""Broken and random messages for user/mcp.c in the chroot of test/pc.sh: mcp_fuzz.py RUN.sh ROUNDS. Every line that comes back must be
JSON, every request with an id must be answered once, and what Python's parser refuses must be refused here."""
import json, os, random, subprocess, sys
run, rounds = sys.argv[1], int(sys.argv[2]); bad = 0
class No(Exception): pass
def const(x): raise No
META = {'io.modelcontextprotocol/protocolVersion': '2026-07-28', 'io.modelcontextprotocol/clientCapabilities': {}}
def value(r, d=0):
    k = r.randrange(9 if d < 5 else 6)
    if k == 0: return r.choice([True, False, None])
    if k == 1: return r.choice([0, -1, 1.5, 1e30, -2.5e-7, 123456789012345678901234567890])
    if k < 6: return ''.join(r.choice(['a', '"', '\\', '\n', '\t', 'ü', '€', '😀', '\x01', '{', '}', ',', ':', '/', ' ']) for _ in range(r.randrange(12)))
    if k < 8: return {str(value(r, 9)): value(r, d + 1) for _ in range(r.randrange(4))}
    return [value(r, d + 1) for _ in range(r.randrange(4))]
def message(r, n):
    m = {'jsonrpc': '2.0', 'id': r.choice([n, n, n, f'x{n}', f'"ü{n}'])}; m['method'] = r.choice(['tools/list', 'tools/call', 'tools/call', 'tools/call', 'server/discover', 'initialize', 'ping', 'nothing/here', value(r)])
    if m['method'] == 'tools/call':
        m['params'] = {'name': r.choice(['read_file', 'read_file', 'nothing', 'run_command', 'write_file', value(r)]), 'arguments': r.choice([{'path': r.choice(['/etc/hostname', '/etc', '/bin/sh', '', '/' * 300, 'x\0y', value(r)]), 'offset': r.choice([0, 5, -1, 2**31, value(r)]), 'length': r.choice([1, 100, 70000, value(r)])}, {'command': r.choice(['echo "a\\b"', 'head -c 300 /dev/urandom', 'exit 3', value(r) if False else 7]), 'timeout_s': r.choice([5, '5', value(r)]), 'max_output': r.choice([0, 10, 500])}, {'path': '/tmp/fuzz', 'content': value(r)}, value(r)])}
    elif r.random() < .5: m['params'] = r.choice([{}, {'protocolVersion': r.choice(['2025-06-18', '1', 5])}, value(r)])
    if r.random() < .4: m.setdefault('params', {}); isinstance(m['params'], dict) and m['params'].__setitem__('_meta', r.choice([META, META, {}, value(r), {**META, 'io.modelcontextprotocol/protocolVersion': value(r)}]))
    items = list(m.items()); r.shuffle(items); return json.dumps(dict(items), ensure_ascii=r.random() < .5).encode()
for i in range(rounds):
    r = random.Random(i); lines = []; want = []
    for n in range(r.randrange(1, 25)):
        b = message(r, n)
        if r.random() < .5:
            for _ in range(r.randrange(1, 4)): k = r.randrange(len(b)); b = b[:k] + r.choice([b'', b'"', b'\\', b'{', b'}', b'[', b',', b'\\u12', b'\\ud83d', b'0', b'-', b'.', b'e', b'\0', b'\x02', bytes([r.randrange(256)]), b'[' * 40, b[:k]]) + b[k + r.randrange(3):]
        b = b.replace(b'\n', b' ').replace(b'\r', b' ')
        if r.random() < .01: b = b[:-1] + b',"y":"' + b'z' * r.randrange(60000, 90000) + b'"}'
        lines.append(b)
        try:
            m = json.loads(b.decode('utf8'), parse_constant=const); deep = b.count(b'[' * 24) > 0 or b.count(b'{' ) > 20; ids = m.get('id') if isinstance(m, dict) else None
            if len(b) > 65000 or deep: want.append('any')
            elif not b.strip(): want.append('none')
            elif isinstance(m, dict) and 'id' not in m: want.append('any')
            else: want.append(('ok', ids))
        except (No, ValueError): want.append('any' if len(b) > 65000 else 'parse')
    p = subprocess.run([run, '-c', 'mcp' + (' --read-only' if i % 2 else '')], input=b'\n'.join(lines) + b'\n', capture_output=True, timeout=60); got = []
    try: got = [json.loads(l) for l in p.stdout.split(b'\n') if l]
    except ValueError as e: print('round', i, 'answers with bad JSON', e); bad += 1; continue
    if p.returncode: print('round', i, 'exit', p.returncode, p.stderr[-200:]); bad += 1; continue
    # in order: each expected answer, where lines that may or may not be answered are skipped over
    k = 0
    for b, w in zip(lines, want):
        g = got[k] if k < len(got) else None; code = g and g.get('error', {}).get('code')
        if w == 'none': continue
        if w == 'any': break		# from here on it is not known which answer belongs to which line
        if g is None and any(b'run_command' in x for x in lines): break     # the input ended while a program was running: the rest is dropped
        if w == 'parse':
            if code != -32700: print('round', i, 'should be refused:', b[:200], g); bad += 1; break
        elif code == -32700 or g is None or (type(w[1]) in (int, str) and w[1] != g['id']): print('round', i, 'answer to', b[:300], g and str(g)[:200]); bad += 1; break
        k += 1
print(rounds, 'rounds,', bad, 'bad'); sys.exit(bool(bad))
