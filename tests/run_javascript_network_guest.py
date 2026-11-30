"""Exercise native guest HTTP using only a loopback fixture server."""
from http.server import BaseHTTPRequestHandler, HTTPServer
from threading import Thread
import subprocess
import sys

resources = {
    '/main.js': "import {base} from './nested/value.js';globalThis.networkAnswer=base+(await (await fetch('/data.json')).json()).increment;",
    '/nested/value.js': 'export const base=40;',
    '/data.json': '{"increment":2}',
}
class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        body = resources.get(self.path, 'missing').encode()
        self.send_response(200 if self.path in resources else 404)
        self.send_header('Content-Type', 'application/javascript' if self.path.endswith('.js') else 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def log_message(self, *args):
        pass

server = HTTPServer(('127.0.0.1', 18093), Handler)
Thread(target=server.serve_forever, daemon=True).start()
try:
    result = subprocess.run(
        [sys.argv[1], '-machine', 'pc,accel=tcg', '-cpu', 'max', '-m', '128M',
         '-kernel', sys.argv[2], '-display', 'none', '-serial', 'stdio',
         '-monitor', 'none', '-nic', 'user,model=rtl8139', '-no-reboot',
         '-device', 'isa-debug-exit,iobase=0xf4,iosize=0x04'],
        capture_output=True, text=True, timeout=45)
    print(result.stdout)
    print(result.stderr, file=sys.stderr)
    sys.exit(0 if result.returncode == 1 and 'ASTRA JS SELFTEST PASSED' in result.stdout
             and 'PASS API native HTTP imports and fetch' in result.stdout else 1)
finally:
    server.shutdown()
    server.server_close()
