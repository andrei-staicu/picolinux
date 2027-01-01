#!/usr/bin/env python3
"""The command mail and the package notify, on the board of test/dev/dev boot, with servers here: a mail server with and without
encryption, patient and not, and what Discord, Telegram, ntfy and a webhook get. And where passwords can be seen: nowhere.  test/notify.py"""
import base64, email, email.policy, json, socket, ssl, threading, time; from onboard import *
U = 'ana@example.org'; PW = 'correct-horse "9" \\x'; letters = []; rules = {'auth': 'PLAIN LOGIN', 'tls': True, 'refuse': None, 'starttls': True}; log = []
def sh(*a): subprocess.run(a, check=True, capture_output=True, cwd=W)
open(W + '/x', 'w').write('subjectAltName=DNS:mail.pico.test\n'); sh('openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', 'ca.key', '-out', 'ca.pem', '-subj', '/CN=Test', '-days', '9', '-addext', 'basicConstraints=critical,CA:TRUE')
sh('openssl', 'req', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256', '-nodes', '-keyout', 's.key', '-out', 's.csr', '-subj', '/CN=mail.pico.test'); sh('openssl', 'x509', '-req', '-in', 's.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key', '-CAcreateserial', '-days', '9', '-extfile', 'x', '-out', 's.pem')
sh(sys.executable, D + '/tools/mkroots.py', W + '/roots', W + '/ca.pem'); ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(W + '/s.pem', W + '/s.key')
def smtp(c, tls):
    try:
        if tls: c = ctx.wrap_socket(c, server_side=True)
        c.settimeout(60); f = c.makefile('rb'); who = None; frm = None; to = []; say = lambda t: c.sendall(t.encode() + b'\r\n')
        time.sleep(rules.get('slow', 0)); say('220-hello\r\n220 mail.pico.test ready')
        while True:
            l = f.readline(); t = l.decode('latin1').rstrip('\r\n'); log.append(('tls ' if tls else 'open ') + t); w = t.upper()
            if not l: return
            if not l.endswith(b'\r\n'): say('500 bare newline'); return
            if rules['refuse'] and w.startswith(rules['refuse'][0]): say(rules['refuse'][1]); continue
            if w.startswith('EHLO'): say('250-mail.pico.test\r\n250-SIZE 1000000' + (f'\r\n250-AUTH {rules["auth"]}' if rules['auth'] and tls else '') + ('\r\n250-STARTTLS' if not tls and rules['starttls'] else '') + '\r\n250 8BITMIME')
            elif w == 'STARTTLS': say('220 go'); c = ctx.wrap_socket(c, server_side=True); f = c.makefile('rb'); tls = True
            elif w.startswith('AUTH PLAIN '):
                p = base64.b64decode(t[11:]).decode().split('\0'); who = p[1] if 'PLAIN' in rules['auth'] and p == ['', U, PW] else None; say('235 ok' if who else '535 5.7.8 Username and Password not accepted')
            elif w == 'AUTH LOGIN': say('334 VXNlcm5hbWU6'); a = base64.b64decode(f.readline()).decode(); say('334 UGFzc3dvcmQ6'); b = base64.b64decode(f.readline()).decode(); who = a if (a, b) == (U, PW) else None; say('235 ok' if who else '535 no')
            elif w.startswith('MAIL FROM:'): frm = t[10:]; say('250 ok')
            elif w.startswith('RCPT TO:'): to.append(t[8:]); say('250 ok')
            elif w == 'DATA':
                say('354 go on'); d = b''
                while not d.endswith(b'\r\n.\r\n') and d != b'.\r\n':
                    l = f.readline(); d += l
                    if not l: return
                letters.append((who, frm, to, tls, email.message_from_bytes(d[:-3], policy=email.policy.default), d)); to = []; say('250 queued')
            elif w == 'QUIT': say('221 bye'); return
            else: say('502 what?')
    except OSError as e: log.append('broke: ' + str(e))
    finally: c.close()
def listen(port, tls):
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind((HOST, port)); s.listen(8)
    def go():
        while True: c, _ = s.accept(); threading.Thread(target=smtp, args=(c, tls), daemon=True).start()
    threading.Thread(target=go, daemon=True).start()
on(f'date -u -s "{time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime())}"'); listen(465, True); listen(587, False); on('rm -rf ~/.mail ~/.notify'); on('cat > /tmp/roots', open(W + '/roots', 'rb').read()); R = 'export SSL_CERT_FILE=/tmp/roots; '
def last(text): return text.strip().split('\n')[-1]
ok('not set up', on('echo x | mail a@b.c'), 'mail: not set up yet: mail setup\n'); ok('a server that is none', last(on('mail setup', 'mail.pico.test\n')).endswith('a server begins with smtps:// or smtp://')); ok('and nothing is kept', on('ls ~/.mail 2> /dev/null'), '')
def setup(server, user=U, pw=PW, frm=U): return on('mail setup', f'{server}\n{user}\n' + (pw + '\n' if user else '') + frm + '\n')
o = setup('smtps://mail.pico.test'); ok('setup', ('Kept in /root/.mail' in o, PW in o, on('ls -l ~/.mail | cut -c1-10').strip()), (True, False, '-rw-------'))
ok('a certificate that nobody vouches for', 'vouch' in on('echo x | mail a@b.c')); ok('nothing was said to that server', [l for l in log if l.startswith('tls')], [])
def mail(args, text, t=120): letters.clear(); log.clear(); o = on(R + 'mail ' + args + '; echo "= $?"', text, t); return o
TEXT = 'Line one\n.\n..two\n\nFrom here: șase µA \U0001f600\n' + 'long ' * 400 + '\nend'
ok('a letter', mail('-s "The oven" bob@example.org eve@example.org', TEXT), '= 0\n'); who, frm, to, tls, m, raw = letters[0]
ok('to whom, from whom', (who, frm, to, tls, m['To'], m['From'], m['Subject']), (U, f'<{U}>', ['<bob@example.org>', '<eve@example.org>'], True, 'bob@example.org, eve@example.org', U, 'The oven')); ok('its text', m.get_content().replace('\r\n', '\n').rstrip('\n'), TEXT)
import datetime; ok('its date', abs((m['Date'].datetime - datetime.datetime.now(datetime.timezone.utc)).total_seconds()), lambda s: s < 400); ok('day of the week', m['Date'].datetime.strftime('%a'), str(m['Date'])[:3]); ok('lines are not too long', max(map(len, raw.split(b'\r\n'))), lambda n: n <= 78)
s = 'Temperatura în cuptor: șaptezeci și două de grade, prea mult pentru o pâine \U0001f35e'; mail(f"-s '{s}' bob@example.org", ''); ok('a subject with other letters, an empty letter', (letters[0][4]['Subject'], letters[0][4].get_content().strip()), (s, ''))
mail("-s 'a\nBcc: thief@example.org' bob@example.org", 'x'); ok('a subject cannot add lines', (letters[0][4]['Bcc'], letters[0][2]), (None, ['<bob@example.org>']))
b = bytes(range(256)) * 90 + b'x'; on('cat > "/tmp/a b.bin"', b); ok('with a file', mail('-s F -a "/tmp/a b.bin" bob@example.org', 'see there'), '= 0\n'); p = list(letters[0][4].iter_parts()); ok('the file', (p[0].get_content().strip(), p[1].get_filename(), p[1].get_content() == b), ('see there', 'a b.bin', True))
ok('a file that is not there', mail('-a /tmp/none bob@example.org', 'x'), 'mail: /tmp/none: No such file or directory\n= 1\n'); ok('addresses that are none', [mail(f"'{a}'", 'x')[-4:] for a in ('bob', 'a@b>\r\nDATA', '@x', 'a b@c', '')] + letters, ['= 1\n'] * 5)
rules['auth'] = 'LOGIN'; ok('a server that knows only LOGIN', (mail('bob@example.org', 'x'), letters[0][0]), ('= 0\n', U)); rules['auth'] = 'PLAIN LOGIN'
setup('smtps://mail.pico.test', pw='wrong'); ok('a wrong password', mail('bob@example.org', 'x'), 'mail: the mail server says: 535 5.7.8 Username and Password not accepted\n= 1\n'); setup('smtps://mail.pico.test')
for what, text in (('RCPT', '550 no such user'), ('MAIL', '452 full'), ('DATA', '554 no')): rules['refuse'] = (what, text); ok(f'refused: {what}', mail('bob@example.org', 'x'), f'mail: the mail server says: {text}\n= 1\n')
rules['refuse'] = None; rules['slow'] = 9; ok('a slow server', mail('bob@example.org', 'x'), '= 0\n'); rules['slow'] = 0
setup('smtp://mail.pico.test'); ok('STARTTLS', (mail('bob@example.org', 'x'), letters[0][3], [l for l in log if l.startswith('open')]), ('= 0\n', True, ['open EHLO pico.local', 'open STARTTLS']))
rules['starttls'] = False; ok('no encryption: no password', (mail('bob@example.org', 'x'), any('AUTH' in l for l in log)), ('mail: this server does not encrypt, so it does not get the password\n= 1\n', False)); setup('smtp://mail.pico.test', user=''); ok('without a password it may be open', (mail('bob@example.org', 'x'), letters[0][3]), ('= 0\n', False)); rules['starttls'] = True
setup('smtps://mail.pico.test'); rules['slow'] = 6; x = on(R + '(echo x | mail bob@example.org &) ; sleep 2; ps aux; for p in /proc/[0-9]*; do cat $p/cmdline $p/environ; done 2> /dev/null | tr "\\0" " "; dmesg; sleep 12'); rules['slow'] = 0; ok('the password is in no list of programs', ('correct-horse' in x, 'mail bob' in x), (False, True))

# ---- notify ----
got = []; status = [204]
def answer(q): got.append((q.path, q.headers.get('Content-Type'), q.text)); return status[0], 'application/json', '{"ok":true}'
serve(8097, answer); install('notify'); B = f'http://{HOST}:8097'
ok('not set up', on('notify hello'), 'notify: not set up yet: notify setup\n'); ok('nothing chosen', last(on('notify setup', '9\n')), lambda s: s.endswith('notify: nothing was changed'))
def place(text): got.clear(); return on(R + 'notify setup', text)
o = place(f'1\n{B}/api/webhooks/1/SECRET\n\n'); ok('Discord', ('It got through' in o, got[0][0], got[0][1], json.loads(got[0][2])), (True, '/api/webhooks/1/SECRET', 'application/json', {'content': 'Hello from pico', 'allowed_mentions': {'parse': []}}))
o = place(f'3\ntop-ic_1\n{B}\n\n'); ok('ntfy', ('It got through' in o, got), (True, [('/top-ic_1', 'text/plain', 'Hello from pico')])); o = place(f'5\n{B}/hook\nfamily\n'); ok('a webhook', ('It got through' in o, json.loads(got[0][2])), (True, {'text': 'Hello from pico'}))
ok('Telegram before it is set up', 'first: pkg install telegram' in place('2\n')); on('mkdir -p ~/.telegram; cat > ~/.telegram/send', f'url = "{B}/bot1:T/sendMessage"\nheader = "Content-Type: application/json"\n'); on('echo 7000000001 > ~/.telegram/owner'); o = place('2\n\n'); ok('Telegram', (got[0][0], json.loads(got[0][2])), ('/bot1:T/sendMessage', {'chat_id': 7000000001, 'text': 'Hello from pico'}))
letters.clear(); o = place('4\nbob@example.org\n\n'); ok('mail', ('It got through' in o, letters[0][2], letters[0][4].get_content().strip()), (True, ['<bob@example.org>'], 'Hello from pico'))
ok('the places, the first one first', [l.split() for l in on('notify list').splitlines()], lambda l: l[0] == ['discord', 'discord'] and sorted(l) == [['discord', 'discord'], ['family', 'webhook'], ['mail', 'mail'], ['ntfy', 'ntfy'], ['telegram', 'telegram']]); ok('files only for the owner', set(on('ls -l ~/.notify | grep -v total | cut -c1-10').split()), {'-rw-------'})
def tell(cmd, text=''): got.clear(); return on(cmd + '; echo "= $?"', text), [json.loads(t)['content'] if 'content' in t else t for _, _, t in got]
ok('words', tell('notify the oven is "hot  now"'), ('= 0\n', ['the oven is hot  now'])); odd = 'a "b" \\ $(reboot) `reboot` \'x\' ; | & {c} ș \U0001f600\ttab'; ok('odd letters', tell('notify "$(cat)"', odd), ('= 0\n', [odd])); ok('what a command says', tell('printf "one\\ntwo\\n" | notify'), ('= 0\n', ['one\ntwo\n']))
ok('another place', tell('notify -t ntfy hi there'), ('= 0\n', ['hi there'])); ok('one that is not there', tell('notify -t none hi'), ("notify: there is no place 'none': notify setup\n= 1\n", [])); ok('a name that is a path', tell('notify -t ../etc/passwd hi')[1], [])
r, g = tell('notify "$(cat)"', 'ș' * 3000); ok('a long one is cut, not in the middle of a letter', (r, g), ('= 0\n', ['ș' * 950])); status[0] = 404; ok('a server that refuses', tell('notify hi')[0], lambda o: '404' in o and o.endswith('= 1\n')); status[0] = 200
on('cat > /tmp/p.lyne', 'import notify\nnotify.message("from a program")\nnotify.to("family", "x {1 + 1}")\ntry: notify.to("nobody", "x")\nexcept e: print "no:", e\n'); got.clear(); ok('import notify', on('picolyne /tmp/p.lyne'), "no: there is no place 'nobody': notify setup\n"); ok('what it sent', [json.loads(t) for _, _, t in got], [{'content': 'from a program', 'allowed_mentions': {'parse': []}}, {'text': 'x 2'}])
letters.clear(); on('cat > /tmp/p.lyne', 'import notify\nnotify.mail("bob@example.org", "It\'s $(reboot) \\"hot\\"", "the text")\n'); ok('notify.mail', (on(R + 'picolyne /tmp/p.lyne'), letters[0][4]['Subject'], letters[0][4].get_content().strip()), ('', 'It\'s $(reboot) "hot"', 'the text'))
ok('remove', (on('notify remove discord; notify list | grep -c .').strip(), on('notify remove discord')), ('4', "notify: there is no place 'discord'\n")); ok('nothing left in /tmp', on('ls /tmp/notify* 2> /dev/null'), ''); ok('free memory afterwards, KB', int(on('free').split('Mem:')[1].split()[2]), lambda k: k > 200)
on('rm -rf ~/.notify ~/.mail ~/.telegram; pkg remove notify'); done()
