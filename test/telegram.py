#!/usr/bin/env python3
"""The package telegram, on the board of test/dev/dev boot, with a server here in the place of api.telegram.org: who may do what, what becomes of
texts that want to be commands, what was said while the board was off, and where the token can be seen.  test/telegram.py"""
import json, threading, time; from onboard import *
TOKEN = '123456789:AAtestTESTtest_TEST-testTESTtest12'; ME = 7000000001; YOU = 666; box = []; sent = []; calls = []; state = {'down': False, 'next': 900000000000099}; lock = threading.Lock()
def message(who, t, chat=None, kind='private', **more):
    with lock: state['next'] += 1; box.append({'update_id': state['next'], 'message': {'message_id': 1, 'from': {'id': who, 'is_bot': False, 'first_name': 'A "b" \u0103'}, 'chat': {'id': chat or who, 'type': kind}, 'date': 1, 'text': t, **more}})
def answer(q):
    calls.append((q.path, q.text))
    if state['down']: return 502, 'text/html', '<html>Bad gateway</html>'
    if not q.path.startswith(f'/bot{TOKEN}/'): return 401, 'application/json', '{"ok":false,"error_code":401,"description":"Unauthorized"}'
    what = q.path.split('/')[-1]; j = json.loads(q.text)
    if what == 'getMe': return 200, 'application/json', '{"ok":true,"result":{"id":5,"is_bot":true,"first_name":"Pico","username":"pico_test_bot"}}'
    if what == 'sendMessage': sent.append((j['chat_id'], j['text'])); return 200, 'application/json', '{"ok":true,"result":{"message_id":2}}'
    end = time.time() + min(j['timeout'], 3)
    while True:
        with lock:
            r = box[-1:] if j['offset'] < 0 else [u for u in box if u['update_id'] >= j['offset']][:1]
            if j['offset'] >= 0: box[:] = [u for u in box if u['update_id'] >= j['offset']]
        if r or time.time() > end: return 200, 'application/json', json.dumps({'ok': True, 'result': r})
        time.sleep(.1)
serve(8099, answer); on('rm -rf ~/.telegram; killall telegram 2> /dev/null'); install('telegram')
ok('not set up', (on('telegram').strip(), on('telegram list').strip()), ('telegram: not set up yet: telegram setup', 'telegram: there is no list yet: telegram setup')); on(f'mkdir -p ~/.telegram; echo http://{HOST}:8099 > ~/.telegram/server')
ok('a text that is no token', [on('telegram setup', t + '\n').strip().endswith('this is no token') for t in ('hello', '123:abc"; reboot #xxxxxxxx', '')], [True] * 3); ok('a token that Telegram does not know', 'does not know this token' in on('telegram setup', TOKEN[:-1] + 'X\n'))
# the code: only the right one, only in a private chat
import subprocess; r = subprocess.Popen(SH + ['telegram setup'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0); message(YOU, 'an old message'); r.stdin.write((TOKEN + '\n').encode()); out = ''
while 'Send this number' not in out or out[-1] != '\n': out += r.stdout.read(1).decode()
code = out.strip().split()[-1]; message(YOU, '111111'); message(YOU, code, chat=-5, kind='group'); time.sleep(4); message(ME, f' {code} '); out += r.communicate(timeout=60)[0].decode(); ok('setup', ('@pico_test_bot' in out, 'another number came' in out, f'number {ME}' in out, sent), (True, True, True, [(ME, 'Hello. I listen to you only.')]))
ok('files only for the owner', on('ls -ld ~/.telegram ~/.telegram/get ~/.telegram/send ~/.telegram/owner | cut -c1-10').split(), ['drwx------'] + ['-rw-------'] * 3)
on('cat >> ~/.telegram/commands', 'two = echo one; echo "two & three" | cat; echo $((6 * 7))\nlong = seq 1 2000\nslow = sleep 60; echo never\nnothing = true\nodd = printf "a\\tb\\\\c \\"q\\" \\033[31m\\n\\303\\240"\nfails = ls /none\nraw = head -c 300 /bin/sh\nasks = cat; echo done\n')
message(ME, 'temp'); sent.clear(); r = subprocess.Popen(SH + ['telegram'], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0); first = b''
while b'I know' not in first: first += r.stdout.read(1)
time.sleep(4); ok('what was said before is not done', sent, [])
def say(t, who=ME, wait=25, **k):
    sent.clear(); message(who, t, **k); end = time.time() + wait
    while time.time() < end and not sent: time.sleep(.2)
    return sent[0] if sent else None
ok('temp', say('temp'), lambda a: a and a[0] == ME and ' C' in a[1]); ok('/Temp, as Telegram likes it', say('/Temp '), lambda a: a and ' C' in a[1]); ok('help', say('/help')[1], lambda t: t.startswith('I know: help, temp, memory') and t.endswith('asks'))
ok('a line of commands from the list', say('two')[1], 'one\ntwo & three\n42'); ok('quotes, tabs, other letters', say('odd')[1], 'a\tb\\c "q" [31m\n\u00e0'); ok('a command that fails says why', 'none' in say('fails')[1]); ok('nothing printed', say('nothing')[1], '(it printed nothing)'); ok('it has no input', say('asks')[1], 'done')
ok('a long answer is cut', len(say('long')[1]), lambda n: 2900 < n <= 3000); ok('one that does not end', say('slow', wait=50)[1], lambda t: 'never' not in t); say('raw'); ok('bytes that are no text do not stop it', say('two')[1], lambda t: '42' in t or 'no text' in t)
on('echo safe > /tmp/mark'); evil = ['temp; rm /tmp/mark', '$(rm /tmp/mark)', '`rm /tmp/mark`', 'temp\nrm /tmp/mark', "'; rm /tmp/mark; '", 'temp | rm /tmp/mark', 'rm /tmp/mark', '#', 'temp = x', '"}],"x":["', '\\', 'help"; rm /tmp/mark; "', '{chr(1)}', 'x' * 4000]
ok('texts that want to be commands', [say(t)[1][:12] for t in evil], ['I know: help'] * len(evil)); ok('none of them did anything', on('cat /tmp/mark').strip(), 'safe')
n = len(sent); ok('a stranger gets no answer', (say('temp', YOU, 6), say('temp', YOU, 6, chat=ME)), (None, None)); ok('nor you in a group', say('temp', ME, 6, chat=-44, kind='group'), None); ok('a message without a text', say('', ME, 20) and True)
sent.clear(); ok('telegram say', (on('telegram say "it is done:" 5 \\"x\\"'), [s for s in sent if s[1].startswith('it is')]), ('', [(ME, 'it is done: 5 "x"')]))
state['down'] = True; time.sleep(6); state['down'] = False; ok('Telegram was away for a while', say('temp', wait=40), lambda a: a and ' C' in a[1])
x = on('sleep 1; ps aux; for p in /proc/[0-9]*; do cat $p/cmdline $p/environ; done 2> /dev/null | tr "\\0" " "; dmesg; logbook 2> /dev/null; logbook issue < /dev/null 2> /dev/null; cat /data/log/* 2> /dev/null'); ok('the token is in no list of programs, no log and no report', (TOKEN[10:] in x, 'curl' in x), (False, True)); on('adduser guest > /dev/null 2>&1'); ok('another user cannot read it', TOKEN[10:] in on("su guest -c 'cat /root/.telegram/get; grep -r AAtest /root /tmp /data 2> /dev/null'"), False)
on('killall telegram'); o = r.communicate(timeout=20)[0].decode(); ok('strangers are noted on the board', f'somebody else, number {YOU}, 1 so far' in o); ok('free memory afterwards, KB', int(on('free').split('Mem:')[1].split()[2]), lambda k: k > 200); on('rm -rf ~/.telegram'); done()
