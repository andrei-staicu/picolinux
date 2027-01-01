"""For the tests of packages that need the network, on the board of test/dev/dev boot: on(COMMAND) runs it there; install(NAMES) puts packages
into a list signed with a key for tests and fetches them with pkg; serve(PORT, FUNCTION) is a web server on 10.7.0.1, where the function gets
the request (.path .headers .text) and gives (status, type, text) or answers by itself and gives None."""
import http.server, os, re, subprocess, sys, tempfile, threading; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from play import *
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); HOST = '10.7.0.1'; W = tempfile.mkdtemp(); SH = [x for x in BOARD if x != '-tt']
def on(cmd, text='', t=120, raw=False):
    r = subprocess.run(SH + [cmd], input=text if isinstance(text, bytes) else text.encode(), capture_output=True, timeout=t); o = r.stdout + r.stderr; on.code = r.returncode
    return o if raw else re.sub(r'\x1b\[[0-9;?]*[a-zA-Z]', '', o.decode('utf-8', 'replace')).replace('\r', '')
class Server(http.server.BaseHTTPRequestHandler):
    def any(self):
        self.text = self.rfile.read(int(self.headers.get('Content-Length') or 0)).decode('utf-8', 'replace'); a = self.server.answer(self)
        if a:
            code, kind, text = a; text = text if isinstance(text, bytes) else text.encode(); self.send_response(code); self.send_header('Content-Type', kind); self.send_header('Content-Length', str(len(text))); self.end_headers()
            try: self.wfile.write(text)
            except OSError: pass
    do_GET = do_POST = any
    def log_message(self, *a): pass
def serve(port, answer): http.server.ThreadingHTTPServer.allow_reuse_address = True; s = http.server.ThreadingHTTPServer((HOST, port), Server); s.daemon_threads = True; s.answer = answer; threading.Thread(target=s.serve_forever, daemon=True).start(); return s
def clock(): on(f'date -u -s "{time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime())}"')	# the simulated board's clock is slow
def install(*names):
    R = W + '/repo'; I = W + '/in'; os.makedirs(I); [os.symlink(f'{D}/packages/{n}', f'{I}/{n}') for n in names]; k = subprocess.run([sys.executable, D + '/tools/mkrepo.py', 'key', W + '/key'], capture_output=True, text=True, check=True).stdout
    subprocess.run([sys.executable, D + '/tools/mkrepo.py', 'build', I, R, W + '/key'], check=True, stdout=subprocess.DEVNULL); s = serve(8090, lambda q: (200, 'x', open(R + q.path, 'rb').read()) if os.path.exists(R + q.path) else (404, 'x', ''))
    on(f'cp /etc/pkg.conf /tmp/pkg.conf.was; cat > /etc/pkg.conf; rm -f /data/pkg/index', f'repo http://{HOST}:8090\n{k}'); o = on('pkg update; pkg remove ' + ' '.join(names) + ' > /dev/null 2>&1; pkg install ' + ' '.join(names)); s.shutdown(); on('cp /tmp/pkg.conf.was /etc/pkg.conf')
    ok('installed: ' + ' '.join(names), [n for n in names if f'{n} 1' not in o or ' installed' not in o] or 'all', 'all'); return o
