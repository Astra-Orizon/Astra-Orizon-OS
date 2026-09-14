#!/usr/bin/env python3
"""Optional public DNS/HTTPS smoke test; needs internet access."""
import os
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
os.chdir(root)
(root/"build/network-test").mkdir(parents=True,exist_ok=True)
# Force rebuild because the test-only and public-root profiles differ.
build=subprocess.run(['make','-B','network-selftest-kernel','NETWORK_TEST_FLAGS=-DASTRA_NETWORK_LIVE'],capture_output=True)
(root/'build/network-test/live-build.log').write_bytes(build.stdout+build.stderr)
if build.returncode:raise SystemExit('Live test kernel build failed')
try:
    result=subprocess.run(['qemu-system-i386','-machine','pc,accel=tcg','-cpu','max','-m','128M',
        '-kernel','build/network-test/kernel.bin','-display','none','-serial','stdio','-monitor','none',
        '-nic','user,model=rtl8139','-no-reboot','-device','isa-debug-exit,iobase=0xf4,iosize=0x04'],
        capture_output=True,timeout=120)
    (root/'build/network-test/live.log').write_bytes(result.stdout+result.stderr)
    print(result.stdout.decode(errors='replace'))
    raise SystemExit(0 if result.returncode==1 and b'ASTRA NETWORK SELFTEST PASSED' in result.stdout else 1)
except subprocess.TimeoutExpired as exc:
    (root/'build/network-test/live.log').write_bytes((exc.stdout or b'')+(exc.stderr or b''))
    print((exc.stdout or b'').decode(errors='replace'))
    raise SystemExit('Live network test timed out')
