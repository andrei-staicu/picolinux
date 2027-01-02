#!/usr/bin/env python3
"""The package tailscale, on the board of test/dev/dev boot. The server is Headscale, a free one for the clients of Tailscale, with its relay; the
other computer is this one, with the same client compiled for it, and a WireGuard partner in Python that shares no line with it (wgpeer.py).
Not the real Tailscale: that one is tried by hand.   HEADSCALE=PATH test/tailscale.py   (headscale_0.26.1_linux_amd64 from its releases; as root)"""
import atexit, json, os, re, shutil, signal, socket, socketserver, ssl, subprocess, sys, threading, time; from onboard import *
HS = os.environ.get('HEADSCALE', '/tmp/ts/headscale'); N = 'hs.pico.test'; PORT = 443; C = W + '/c.yaml'; HD = '/tmp/tailscale-host'; procs = []
def sh(*a, **k):
    r = subprocess.run(a, capture_output=True, text=True, **{'cwd': W, **k})
    if r.returncode: sys.exit(f'{a}: {r.stdout}{r.stderr}' + (open(W + '/hs.log').read()[-1500:] if os.path.exists(W + '/hs.log') else ''))
    return r.stdout
def start(log, *a, **env): p = subprocess.Popen(a, stdout=open(f'{W}/{log}', 'a'), stderr=subprocess.STDOUT, env={**os.environ, **env}, start_new_session=True); procs.append(p); return p
def end(p):
    try: os.killpg(p.pid, signal.SIGTERM); p.wait(10)
    except (ProcessLookupError, subprocess.TimeoutExpired): pass
@atexit.register
def over(): [end(p) for p in procs]; subprocess.run(['ip', 'link', 'del', 'ts0'], capture_output=True)
if N not in open('/etc/hosts').read(): open('/etc/hosts', 'a').write(f'{HOST} {N}\n')
open(W + '/x', 'w').write(f'subjectAltName=DNS:{N}\n'); sh('openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', 'ca.key', '-out', 'ca.pem', '-subj', '/CN=Test', '-days', '9', '-addext', 'basicConstraints=critical,CA:TRUE')
sh('openssl', 'req', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256', '-nodes', '-keyout', 's.key', '-out', 's.csr', '-subj', '/CN=' + N); sh('openssl', 'x509', '-req', '-in', 's.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key', '-CAcreateserial', '-days', '9', '-extfile', 'x', '-out', 's.pem'); sh(sys.executable, D + '/tools/mkroots.py', W + '/roots', W + '/ca.pem')
# besides the real one a list as long as Tailscale's: 30 regions with three relays each, where nobody answers
open(W + '/relays', 'w').write('regions:\n' + ''.join(f'  {r}:\n    regionid: {r}\n    regioncode: r{r}\n    regionname: "Far away {r}"\n    nodes:\n' + ''.join(f'      - {{name: {r}{k}, regionid: {r}, hostname: derp{r}{k}.example.net, ipv4: 192.0.2.{r * 3 + i}, ipv6: "2001:db8::{r}:{i}", stunport: 0, stunonly: false, derpport: 0}}\n' for i, k in enumerate('abc')) for r in range(1, 31)))
open(C, 'w').write(f'''server_url: https://{N}
listen_addr: {HOST}:{PORT}
metrics_listen_addr: 127.0.0.1:9490
grpc_listen_addr: 127.0.0.1:50443
tls_cert_path: {W}/s.pem
tls_key_path: {W}/s.key
noise: {{ private_key_path: {W}/noise.key }}
prefixes: {{ v4: 100.64.0.0/10, allocation: sequential }}
derp: {{ server: {{ enabled: true, region_id: 999, region_code: test, region_name: Test, stun_listen_addr: "{HOST}:3478", private_key_path: {W}/derp.key, automatically_add_embedded_derp_region: true, ipv4: {HOST} }}, urls: [], paths: [{W}/relays], auto_update_enabled: false }}
disable_check_updates: true
database: {{ type: sqlite, sqlite: {{ path: {W}/db }} }}
policy: {{ mode: file, path: {W}/acl }}
dns: {{ magic_dns: true, base_domain: example.com, override_local_dns: false, nameservers: {{ global: [] }} }}
unix_socket: {W}/sock
''')
def rules(*a): open(W + '/acl', 'w').write(json.dumps({'acls': [{'action': 'accept', 'src': s, 'dst': d} for s, d in a]}))
def hs(*a): return sh(HS, '-c', C, *a)
def server(): p = start('hs.log', HS, '-c', C, 'serve'); time.sleep(4); return p
def computer(**env): shutil.rmtree(HD, ignore_errors=True) if env.pop('new', 0) else 0; os.makedirs(HD, exist_ok=True); open(HD + '/conf', 'w').write(f'server https://{N}\nhostname computer\nauthkey {key}\n'); return start('host.log', W + '/tsh', 'run', '-v', SSL_CERT_FILE=W + '/ca.pem', CURL_CA_BUNDLE=W + '/ca.pem', **env)
def wait(f, t=60):
    end = time.time() + t
    while time.time() < end:
        try: r = f()
        except (subprocess.SubprocessError, OSError): r = None
        if r: return r
        time.sleep(1)
    return False
def state(): return on('tailscale status').split('\n')
def far(cmd, ip=None, t=60): r = subprocess.run(['timeout', str(t)] + [x if x != 'root@10.7.0.57' else 'root@' + (ip or board) for x in SH] + [cmd], capture_output=True, text=True); return r.stdout + r.stderr
def reached(port=22, t=8): return subprocess.run(['nc', '-z', '-w', str(t), board, str(port)], capture_output=True).returncode == 0
subprocess.run(['gcc', '-DHOST', '-O1', '-fsanitize=address,undefined', '-w', '-o', W + '/tsh', D + '/packages/tailscale/tailscaled.c', D + '/boot/crypto/monocypher.c'], check=True)
# the account side goes over port 80, as with Tailscale's own server: what it says is encrypted without TLS
class Port80(socketserver.BaseRequestHandler):
    def handle(s):
        try: far_ = socket.create_connection((HOST, PORT)); far_ = ssl._create_unverified_context().wrap_socket(far_, server_hostname=N)
        except OSError: return
        def over(a, b):
            try:
                while d := a.recv(4096): b.sendall(d)
            except OSError: pass
            for x in (a, b):
                try: x.shutdown(socket.SHUT_RDWR)
                except OSError: pass
        t = threading.Thread(target=over, args=(far_, s.request), daemon=True); t.start(); over(s.request, far_); t.join(5)
socketserver.ThreadingTCPServer.allow_reuse_address = socketserver.ThreadingTCPServer.daemon_threads = True; x = socketserver.ThreadingTCPServer((HOST, 80), Port80); threading.Thread(target=x.serve_forever, daemon=True).start()
rules((['*'], ['*:*'])); srv = server(); hs('users', 'create', 'andrei'); key = hs('preauthkeys', 'create', '-u', '1', '--reusable', '-e', '24h').split()[-1]; pc = computer(new=1)
free = lambda: int(on('free').split('Mem:')[1].split()[2]); on('tailscale logout > /dev/null 2>&1; rm -rf /etc/tailscale'); clock(); install('tailscale'); time.sleep(1); before = free()
ok('not running', on('tailscale'), 'tailscale: not running; tailscale up\n'); ok('only root', 'only root' in on("adduser guest > /dev/null 2>&1; su guest -c 'tailscale up'")); on('mkdir -p /etc/tailscale; cat > /etc/tailscale/roots', open(W + '/roots', 'rb').read())
# joining as a person does: an address that somebody opens
p = subprocess.Popen(SH + [f'tailscale up --login-server https://{N} --hostname pico'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, bufsize=0); out = b''; t = time.time()
while b'/register/' not in out or not out.endswith(b'\n\n'):
    b = p.stdout.read(1); out += b
    if not b or time.time() - t > 90: break
u = re.search(rb'https://\S+/register/(\S+)', out); ok('up: an address to open', bool(u) or out.decode()); ok('status says it, too', u and u[1].decode() in on('tailscale status')); hs('nodes', 'register', '--user', 'andrei', '--key', u[1].decode())
o = p.communicate(timeout=90)[0].decode(); m = re.search(r'The board is (100\.64\.0\.\d+), pico\.example\.com', o); ok('it is in', bool(m) or o); board = m[1]; ok('ip', on('tailscale ip').strip(), board); ok('files only for the owner', {l[:10] for l in on('ls -l /etc/tailscale').split('\n') if ' ' in l and 'roots' not in l and 'total' not in l}, {'-rw-------'})
me = wait(lambda: [l.split()[0] for l in state() if 'computer' in l])[0]; ok('the other one is in the list', me.startswith('100.64.0.')); ok('ping from here', wait(lambda: subprocess.run(['ping', '-c', '1', '-W', '3', board], capture_output=True).returncode == 0)); ok('ping from the board', wait(lambda: '1 received' in on(f'ping -c 1 {me}')))
ok('the relay that answers, out of 31', wait(lambda: 'relay: region 999' in open(W + '/host.log').read(), 30)); ok('ssh through the tailnet', far('echo $((6 * 7))'), '42\n'); ok('directly, after a moment', wait(lambda: any('direct' in l for l in state()), 40)); [time.sleep(1) for _ in range(int(os.environ.get('HOLD', 0)))]; b = os.urandom(16000); t = time.time(); r = subprocess.run([x if x != 'root@10.7.0.57' else 'root@' + board for x in SH] + ['cat > /tmp/b; cat /tmp/b; rm /tmp/b'], input=b, capture_output=True); why = f'{len(r.stdout)} bytes, {r.stderr!r}, {on("free")}'; r = r.stdout; ok(f'32 KB of data, {32 / (time.time() - t):.0f} KB/s here', r == b or why)
s = serve(8096, lambda q: (200, 'text/plain', 'from the computer')); s2 = subprocess.Popen([sys.executable, '-m', 'http.server', '8095', '--bind', me], cwd=W, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1); ok('from the board to a server there', 'noise.key' in on(f'wget -q -O - http://{me}:8095/')); s2.kill(); ok('the web page', b'PicoLinux' in subprocess.run(['curl', '-s', '--compressed', '-m', '20', '--noproxy', '*', f'http://{board}/'], capture_output=True).stdout)
k = before - free(); ok(f'memory it takes: {k} KB', k < 160); ok('the keys are in no list of programs', on('ps aux').count(key[:12]), 0)
# only through the relay
end(pc); time.sleep(2); pc = computer(TAILSCALE_NODIRECT='1'); ok('through the relay', wait(lambda: far('echo relay', t=20) == 'relay\n', 90)); time.sleep(20); ok('and the board knows it', [l.split()[-1] for l in state() if 'computer' in l], ['relay']); end(pc); pc = computer(); ok('directly again', wait(lambda: far('echo x', t=20) == 'x\n' and any('direct' in l for l in state()), 90))
# the rules
rules((['100.64.0.0/24'], [f'{board}:22'])); os.kill(srv.pid, signal.SIGHUP); ok('a rule for SSH only: SSH', wait(lambda: far('echo in', t=20) == 'in\n')); ok('not the page', wait(lambda: not reached(80, 4))); rules((['100.64.0.77'], [f'{board}:*']), ([board], ['*:*'])); os.kill(srv.pid, signal.SIGHUP); ok('a rule for somebody else: nothing', wait(lambda: not reached(22, 4))); ok('the board still gets out', 'refused' in on(f'nc -z -w 3 {me} 9') or 'closed' in on(f'nc -z -w 3 {me} 9'))
rules((['*'], ['*:*'])); os.kill(srv.pid, signal.SIGHUP); ok('everything again', wait(lambda: reached(80, 4)))
# an independent partner: WireGuard as the paper has it, written in Python; then packets that are wrong

# the server goes away, the board restarts
end(srv); time.sleep(3); ok('without the server the way stays', far('echo still', t=30), 'still\n'); srv = server(); ok('and with it again', wait(lambda: state()[0].endswith('running'), 150)); subprocess.run(SH + ['reboot'], capture_output=True); time.sleep(10); ok('after a restart of the board it is there by itself', wait(lambda: far('echo back', t=20) == 'back\n', 200)); ok('under the same address', on('tailscale ip').strip(), board)
time.sleep(130); ok('new keys after two minutes', far('echo fresh', t=40), 'fresh\n')
# with little memory left: another program holds what it can get
on("sh -c 'ls | sleep 20 | sleep 20 | sleep 20' > /dev/null 2>&1 & sleep 1; tailscale down"); time.sleep(3); ok('down', (on('tailscale'), on('ps aux').count('tailscaled'), on('ls /etc/init.d').strip()), ('tailscale: not running; tailscale up\n', 0, '')); ok('nobody gets in', reached(22, 4), False); ok('the usual way stays', on('echo here'), 'here\n'); time.sleep(20); ok('memory is back, KB', free(), lambda k: k > before - 12)
o = on(f'tailscale up --login-server=https://{N} --authkey={key}'); ok('with a key of the tailnet', 'The board is 100.64.0.' in o or o); on('tailscale logout'); ok('logout: no keys any more', on('ls /etc/tailscale').strip(), 'roots'); on('rm -rf /etc/tailscale; pkg remove tailscale'); done()
