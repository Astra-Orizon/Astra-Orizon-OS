"""Local WebKit integration: page JS, controls and cookie policy."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from threading import Thread
from pathlib import Path
import subprocess, time, urllib.request, urllib.error, re, ssl, sys
root = Path(__file__).resolve().parents[1]
class Fixture(BaseHTTPRequestHandler):
    def do_GET(self):
        cookie = self.headers.get('Cookie', '')
        body = ("<html><title>Astra settings test</title><body><p>server-cookie=" + cookie + "</p>"
                "<p id='result'>JS disabled</p><button id='action'>Click test</button><input id='text'><p id='typed'>No input</p>"
                "<script>document.querySelector('#result').textContent='JS enabled';"
                + ("document.cookie='astra_test=present; path=/; SameSite=Lax';" if self.path == '/set' else '') +
                "document.querySelector('#action').onclick=()=>document.querySelector('#result').textContent='Click passed';"
                "document.querySelector('#text').oninput=e=>document.querySelector('#typed').textContent='Typed '+e.target.value;</script></body></html>").encode()
        if self.path == '/long':
            body=('<html><title>Long HTML test</title><body><p>'+('Long paragraph content '*80)+'</p>'+''.join('<p>Paragraph '+str(i)+'</p>' for i in range(100))+'<div>END OF LONG PAGE</div><button aria-label="Send message"></button></body></html>').encode()
        self.send_response(200); self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
    def log_message(self,*args): pass
server=ThreadingHTTPServer(('127.0.0.1',18094),Fixture)
Thread(target=server.serve_forever,daemon=True).start()
service=subprocess.Popen([str(root/'build/web-compat/AstraWebEngine'),str(root/'tools/web-compat'),'18091'],stdout=subprocess.DEVNULL,stderr=open(root/'build/web-compat/test-service.log','w'))
def call(path, js=1, cookies=1, **extra):
    headers={'X-Astra-JavaScript':str(js),'X-Astra-Cookies':str(cookies),**extra}
    request=urllib.request.Request('http://127.0.0.1:18091'+path,headers=headers)
    with urllib.request.urlopen(request,timeout=35) as result:
        return result.read().decode()
def page(path='/state',js=1,cookies=1):
    return call('/open',js,cookies,**{'X-Astra-URL':'http://127.0.0.1:18094'+path})
try:
    for _ in range(30):
        try:
            if 'Astra Mac WebKit engine ready' in call('/health'):break
        except Exception: time.sleep(.2)
    body=page('/set');assert 'JS enabled' in body,body
    assert 'server-cookie=astra_test=present' in page(), 'Cookie not retained'
    print('PASS compatibility JavaScript and cookie retention',flush=True)
    body=page('/set',cookies=0);assert 'JS enabled' in body,body
    assert 'astra_test=present' not in page(cookies=0),'Cookies accepted while disabled'
    print('PASS cookies disabled',flush=True)
    assert 'server-cookie=astra_test=present' in page(),'Enabled profile lost'
    body=page(js=0);assert 'JS disabled' in body and 'JS enabled' not in body,body
    print('PASS JavaScript disabled independently of compatibility',flush=True)
    body=page();node=re.search(r'data-astra-id="(\d+)"[^>]*>Click test',body).group(1)
    body=call('/click',**{'X-Astra-Node':node});assert 'Click passed' in body,body
    node=re.search(r'data-astra-id="(\d+)" data-astra-input="1"',body).group(1)
    body=call('/input',**{'X-Astra-Node':node,'X-Astra-Text-Hex':'Hello Astra'.encode().hex()});assert 'Typed Hello Astra' in body,body
    print('PASS projected click and text input',flush=True)
    body=page('/long');assert 'END OF LONG PAGE' in body and 'Send message' in body and '...' not in body,body
    assert len(re.findall('<p',body))>100, 'Long text not wrapped'
    assert 'END OF LONG PAGE' in call('/refresh')
    print('PASS long HTML wrapping, accessible controls and refresh',flush=True)
    if '--show' in sys.argv:
        assert 'END OF LONG PAGE' in call('/show')
        print('PASS full WebKit window',flush=True)
    if '--chatgpt' in sys.argv:
        try:
            result=call('/open',**{'X-Astra-URL':'https://chatgpt.com/'})
            (root/'build/web-compat/chatgpt-check.html').write_text(result)
            print('ChatGPT page inspection: '+re.sub('<[^>]*>',' ',result)[:1200],flush=True)
        except Exception as error: print('ChatGPT page inspection failed: '+str(error),flush=True)
    if '--tls' in sys.argv:
        valid=call('/open',**{'X-Astra-URL':'https://example.com/'})
        assert 'Example Domain' in valid,valid
        print('PASS compatibility public HTTPS',flush=True)
        cert=root/'build/web-compat/test-cert.pem';key=root/'build/web-compat/test-key.pem'
        subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-subj','/CN=localhost','-keyout',str(key),'-out',str(cert)],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        key.chmod(0o600)
        tls=ThreadingHTTPServer(('127.0.0.1',18095),Fixture)
        context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);context.load_cert_chain(cert,key)
        tls.socket=context.wrap_socket(tls.socket,server_side=True)
        Thread(target=tls.serve_forever,daemon=True).start()
        try:
            try:call('/open',**{'X-Astra-URL':'https://localhost:18095/'})
            except urllib.error.HTTPError as error:assert error.code==502,error
            else:raise AssertionError('Untrusted HTTPS certificate accepted')
            print('PASS compatibility rejects untrusted HTTPS',flush=True)
        finally:tls.shutdown();tls.server_close()
    if '--guest' in sys.argv:
        result=subprocess.run(['qemu-system-i386','-machine','pc,accel=tcg','-cpu','max','-m','128M','-kernel',str(root/'build/web-compat/guest.bin'),'-display','none','-serial','stdio','-monitor','none','-nic','user,model=rtl8139','-no-reboot','-device','isa-debug-exit,iobase=0xf4,iosize=0x04'],capture_output=True,text=True,timeout=90)
        print(result.stdout,flush=True)
        assert result.returncode==1 and 'ASTRA COMPATIBILITY PASSED' in result.stdout,result.stderr

finally:
    service.terminate();service.wait(timeout=10);server.shutdown();server.server_close()
