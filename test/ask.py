#!/usr/bin/env python3
"""The package ask, on the board of test/dev/dev boot, with a server here that answers as Ollama and OpenAI do: in pieces, with mistakes, too
slowly, not at all. And where the key can be seen: nowhere.  test/ask.py"""
import json, time; from onboard import *
KEY = 'sk-test-9f8e7d6c5b4a'; got = []; mode = ['pieces']; seen = []
def sse(q, pieces, gap=0, done=True, chunk=None):
    q.send_response(200); q.send_header('Content-Type', 'text/event-stream'); q.end_headers()
    for p in pieces:
        d = ('data: ' + (p if p.startswith('{') else json.dumps({'id': 'x', 'choices': [{'index': 0, 'delta': {'role': 'assistant', 'content': p}, 'finish_reason': None}]}, ensure_ascii='\u0219' not in p)) + '\n\n').encode()
        for i in range(0, len(d), chunk or len(d)): q.wfile.write(d[i:i + (chunk or len(d))]); q.wfile.flush(); time.sleep(gap)
    if done: q.wfile.write(b'data: {"choices":[{"delta":{},"finish_reason":"stop"}]}\n\ndata: [DONE]\n\n')
def answer(q):
    got.append((q.path, q.headers, q.text)); m = mode[0]
    if m == 'pieces': sse(q, ['A fuse ', 'melts', ' when too much\n', 'current flows: \u21af 10 \u00b5A "quoted" \\ back', ' \U0001f600', ' și gata'])
    elif m == 'cut': sse(q, ['one două ', 'trei \u2192 patru'], .01, chunk=3)
    elif m == 'slow': time.sleep(22); sse(q, ['late'])
    elif m == 'long': sse(q, ['word%d ' % i for i in range(1500)])
    elif m == 'look': sse(q, ['x ' for _ in range(30)], .2)
    elif m == 'evil': sse(q, ['\x1b[31mred\x1b]0;title\x07 \x9b2J end'])
    elif m == 'broken': sse(q, ['half an ans'], done=False)
    elif m == 'error in it': sse(q, ['so far', '{"error":{"message":"overloaded","type":"server_error"}}'], done=False)
    elif m == 'empty': sse(q, [])
    elif m == 'nothing': q.close_connection = True
    elif m == '401': return 401, 'application/json', json.dumps({'error': {'message': 'Incorrect API key provided.', 'type': 'invalid_request_error'}}, indent=4)
    elif m == 'ollama': return 404, 'application/json', '{"error":"model \\"none\\" not found"}'
    elif m == 'html': return 502, 'text/html', '<html><body>Bad gateway</body></html>'
serve(11434, answer); install('ask'); on('rm -rf ~/.ask')
ok('not set up', on('ask hello'), 'ask: not set up yet: ask setup\n')
for a, w in (('10.7.0.1\nm\n\n', 'ask: an address begins with http:// or https://'), ('http://x"y\nm\n\n', 'ask: this is no address'), ('http://x/v1\n\n\n', 'ask: a model needs a name'), ('http://x/v1\nm\na b\n', 'ask: a key has no blanks and no quotes')): ok(f'setup: {w[5:35]}', on('ask setup', a).strip().split('\n')[-1].split('): ')[-1].split('Address: ')[-1][-len(w):], w)
o = on('ask setup', f'http://{HOST}:11434/v1/\ntest-model\n{KEY}\n'); ok('setup', ('Kept in' in o, 'not encrypted' in o, KEY in o), (True, True, False)); ok('only for the owner', on('ls -ld ~/.ask ~/.ask/* | cut -c1-10').split(), ['drwx------', '-rw-------', '-rw-------'])
def ask(m, q='ask what is a fuse', text='', t=120): mode[0] = m; got.clear(); return on(q + '; echo "= $?"', text, t)
ok('an answer in pieces', ask('pieces', text='\n'), 'A fuse melts when too much\ncurrent flows: \u21af 10 \u00b5A "quoted" \\ back \U0001f600 și gata\n= 0\n'); p, h, t = got[0]; j = json.loads(t)
ok('the request', (p, h['Authorization'], h['Content-Type'], j['model'], j['stream'], j['messages'][-1]), ('/v1/chat/completions', 'Bearer ' + KEY, 'application/json', 'test-model', True, {'role': 'user', 'content': 'what is a fuse'}))
ok('pieces that end in the middle of a letter', ask('cut'), 'one două trei \u2192 patru\n= 0\n'); ok('a model that needs 22 seconds to begin', ask('slow'), 'late\n= 0\n')
ok('a long answer', ask('long').split()[-3:], ['word1499', '=', '0']); ok('commands for the terminal are left out', on('ask x', raw=True) if not mode.__setitem__(0, 'evil') else 0, b'[31mred]0;title 2J end\n')
for m, w, r in (('broken', 'half an ans\nask: the answer broke off', 1), ('error in it', 'so far\nask: overloaded' , 1), ('empty', 'ask: the answer is empty', 1), ('401', 'ask: Incorrect API key provided.', 1), ('ollama', 'ask: model "none" not found', 1), ('html', 'ask: this is no answer of a model: <html><body>Bad gateway</body></html>', 1)): o = ask(m); ok(f'answer: {m}', o, f'{w}\n= {r}\n')
ok('answer: nothing', ask('nothing').split('\n')[-3:], ['ask: no answer came', '= 1', ''])
ask('pieces', 'ask "wrong \\"here\\"?"', 'line one\n\ttab "q" \\n \x1b[0m ăî\n'); ok('with what a command says', json.loads(got[0][2])['messages'][-1]['content'], 'wrong "here"?\n\nline one\n\ttab "q" \\n \x1b[0m ăî')
ask('pieces', 'ask big', 'x' * 20000); ok('no more than 6000 letters of it', len(json.loads(got[0][2])['messages'][-1]['content']), lambda n: 5900 < n <= 6010)
mode[0] = 'pieces'; got.clear(); p = Play(BOARD + ['ask'], ['first?\r', 'and "second"\r', '\r'], 90, 24, quiet=2.5, first=15, limit=60, end=10); m = [json.loads(t)['messages'] for _, _, t in got]
ok('a talk remembers', ([len(x) for x in m], m[-1][1]['content'], m[-1][2]['role'], m[-1][2]['content'][:12], m[-1][3]['content'], p.code), ([2, 4], 'first?', 'assistant', 'A fuse melts', 'and "second"', 0))
# the key: while an answer comes, everything that somebody could look at
mode[0] = 'look'; x = on('(ask slowly > /dev/null &) ; sleep 2; ps aux; for p in /proc/[0-9]*; do cat $p/cmdline $p/environ; done 2> /dev/null | tr "\\0" " "; ls -ld /tmp/.ask.*; sleep 1; dmesg; logbook 2>/dev/null; logbook issue 2> /dev/null < /dev/null; history 2> /dev/null; cat /data/log/* /var/log/* 2> /dev/null')
ok('the key is in no list of programs, no log and no report', (KEY in x, 'curl' in x, 'drwx------' in x), (False, True, True))
on('adduser guest > /dev/null 2>&1'); ok('another user cannot read it', KEY in on("su guest -c 'cat /root/.ask/curl; grep -r sk-test /root /tmp /data 2> /dev/null'"), False); time.sleep(5)
ok('nothing left in /tmp', on('ls -d /tmp/.ask* 2> /dev/null'), ''); on('rm -rf ~/.ask'); done()
