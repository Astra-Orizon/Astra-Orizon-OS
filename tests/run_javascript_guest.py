#!/usr/bin/env python3
"""Bounded, offline native JavaScript verification."""
import subprocess
import sys

try:
    result = subprocess.run(
        [sys.argv[1], "-machine", "pc,accel=tcg", "-m", "128M",
         "-kernel", sys.argv[2], "-display", "none", "-serial", "stdio",
         "-monitor", "none", "-nic", "none", "-no-reboot",
         "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04"],
        capture_output=True, text=True, timeout=45,
    )
except subprocess.TimeoutExpired as error:
    print("Astra JavaScript guest test timed out.", file=sys.stderr)
    if error.stdout:
        print(error.stdout)
    sys.exit(1)
print(result.stdout, end="")
if result.stderr:
    print(result.stderr, file=sys.stderr, end="")
sys.exit(0 if result.returncode == 1 and
         "ASTRA JS SELFTEST PASSED" in result.stdout and
         "FAIL JS" not in result.stdout else 1)
