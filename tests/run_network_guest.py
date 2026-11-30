#!/usr/bin/env python3
"""Local TLS/HTTP/DNS fixtures. No public internet or production trust-store changes."""
import contextlib
import os
from pathlib import Path
import shutil
import socket
import ssl
import struct
import subprocess
import threading

ROOT = Path(__file__).resolve().parents[1]
os.chdir(ROOT)
OUT = ROOT / 'build/network-test'
OUT.mkdir(parents=True, exist_ok=True)
OPENSSL = shutil.which('openssl') or 'openssl'
homebrew_openssl = Path('/opt/homebrew/opt/openssl@3/bin/openssl')
if homebrew_openssl.exists():
    OPENSSL = str(homebrew_openssl)
def run(*args, **kwargs):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, **kwargs)

# Separate test-only roots; only the test kernel includes these.
for name, alg in [('rsa','rsa:2048'), ('ec','ec'), ('untrusted','rsa:2048')]:
    extra=['-pkeyopt','ec_paramgen_curve:P-256'] if alg=='ec' else []
    run(OPENSSL,'req','-x509','-newkey',alg,*extra,'-nodes','-days','2',
        '-subj',f'/CN={name} fixture','-addext','subjectAltName=DNS:astra.test',
        '-keyout',str(OUT/f'{name}.key'),'-out',str(OUT/f'{name}.pem'))
    (OUT/f'{name}.key').chmod(0o600)
for name in ['rsa','ec','expired']:
    signer='rsa' if name=='expired' else name
    run(OPENSSL,'req','-new','-key',str(OUT/f'{signer}.key'),'-subj','/CN=astra.test',
        '-out',str(OUT/f'{name}.csr'))
    (OUT/'leaf.ext').write_text('subjectAltName=DNS:astra.test\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\n')
    run(OPENSSL,'x509','-req','-in',str(OUT/f'{name}.csr'),'-CA',str(OUT/f'{signer}.pem'),
        '-CAkey',str(OUT/f'{signer}.key'),'-CAcreateserial','-days','0' if name=='expired' else '1',
        '-extfile',str(OUT/'leaf.ext'),'-out',str(OUT/f'{name}-leaf.pem'))
(OUT/'trusted.pem').write_bytes((OUT/'rsa.pem').read_bytes()+(OUT/'ec.pem').read_bytes())
run('make','-C','upstream/bearssl','-j8','tools')
(OUT/'network_test_roots.h').write_bytes(run('upstream/bearssl/build/brssl','ta',str(OUT/'trusted.pem')).stdout)
result=run('make','-B','-j8','network-selftest-kernel')
(OUT/'build.log').write_bytes(result.stdout+result.stderr)

listeners=[]
def serve(port, name=None):
    ctx=None
    if name:
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.minimum_version=ctx.maximum_version=ssl.TLSVersion.TLSv1_2
        ctx.set_ciphers('ECDHE-ECDSA-AES128-GCM-SHA256' if name=='ec' else 'ECDHE-RSA-AES128-GCM-SHA256')
        ctx.load_cert_chain(OUT/(f'{name}-leaf.pem' if name!='untrusted' else 'untrusted.pem'),OUT/('rsa.key' if name=='expired' else f'{name}.key'))
    listener=socket.socket();listener.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
    listener.bind(('127.0.0.1',port));listener.listen();listeners.append(listener)
    def worker():
        while True:
            try: conn,_=listener.accept()
            except OSError:return
            try:
                conn.settimeout(15)
                if ctx:conn=ctx.wrap_socket(conn,server_side=True)
                request=b''
                while b'\r\n\r\n' not in request:request+=conn.recv(4096)
                if f'Host: astra.test:{port}\r\n'.encode() not in request:raise ValueError('Missing origin port')
                if ctx:
                    body=b'<p>'+b'A'*180000+b'</p>' if name=='rsa' else b'<p>Astra TLS</p>'
                    response=b'HTTP/1.0 200 OK\r\nContent-Length: '+str(len(body)).encode()+b'\r\n\r\n'+body
                else:response=b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n6\r\n world\r\n0\r\n\r\n'
                # Fragment the wire response to exercise buffering.
                for i in range(0,len(response),1733):conn.sendall(response[i:i+1733])
                if ctx:
                    with contextlib.suppress(OSError):conn.unwrap()
            except (OSError,ValueError):pass
            finally:conn.close()
    threading.Thread(target=worker,daemon=True).start()

for port,name in [(18443,'rsa'),(18444,'untrusted'),(18445,'ec'),(18446,'expired'),(18082,None)]:serve(port,name)
def dns_reply(query, tcp=False):
    end=12
    while query[end]: end+=query[end]+1
    end+=5
    question=query[12:end]
    cname=query[12:14]==b'\x01a'
    truncated=query[12:22]==b'\x09truncated'
    flags=0x8380 if truncated and not tcp else 0x8180
    if flags==0x8380:answer=b''
    elif cname:answer=b'\xc0\x0c'+struct.pack('!HHIH',5,1,60,4)+b'\x01b\xc0\x0e'
    else:answer=b'\xc0\x0c'+struct.pack('!HHIH',1,1,60,4)+b'\x01\x02\x03\x04'
    return query[:2]+struct.pack('!HHHHH',flags,1,int(bool(answer)),0,0)+question+answer
udp=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);udp.bind(('127.0.0.1',18553));listeners.append(udp)
def dns_udp():
    while True:
        try:
            query,addr=udp.recvfrom(4096);udp.sendto(dns_reply(query),addr)
        except OSError:return
threading.Thread(target=dns_udp,daemon=True).start()
tcp=socket.socket();tcp.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);tcp.bind(('127.0.0.1',18553));tcp.listen();listeners.append(tcp)
def dns_tcp():
    while True:
        try:conn,_=tcp.accept()
        except OSError:return
        with conn:
            conn.settimeout(10)
            try:
                header=conn.recv(2);size=struct.unpack('!H',header)[0];query=b''
                while len(query)<size:query+=conn.recv(size-len(query))
                answer=dns_reply(query,True);conn.sendall(struct.pack('!H',len(answer))+answer)
            except (OSError,struct.error):pass
threading.Thread(target=dns_tcp,daemon=True).start()
try:
    result=subprocess.run([os.environ.get('QEMU','qemu-system-i386'),'-machine','pc,accel=tcg',
        '-cpu','max','-m','128M','-kernel',str(OUT/'kernel.bin'),'-display','none','-serial','stdio',
        '-monitor','none','-nic','user,model=rtl8139','-no-reboot',
        '-device','isa-debug-exit,iobase=0xf4,iosize=0x04'],capture_output=True,timeout=120)
    (OUT/'guest.log').write_bytes(result.stdout+result.stderr)
    print(result.stdout.decode(errors='replace'))
    print(result.stderr.decode(errors='replace'))
    raise SystemExit(0 if result.returncode==1 and b'ASTRA NETWORK SELFTEST PASSED' in result.stdout else 1)
except subprocess.TimeoutExpired as exc:
    (OUT/'guest.log').write_bytes((exc.stdout or b'')+(exc.stderr or b''))
    print((exc.stdout or b'').decode(errors='replace'))
    raise SystemExit('Native network test timed out')
finally:
    for listener in listeners:listener.close()
