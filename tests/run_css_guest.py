#!/usr/bin/env python3
"""Boot the actual Astra test kernel with no network, disks or host services."""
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
    print("Astra CSS guest test timed out.", file=sys.stderr)
    if error.stdout:
        print(error.stdout.decode(errors="replace") if isinstance(error.stdout, bytes) else error.stdout)
    sys.exit(1)
print(result.stdout, end="")
if result.stderr:
    print(result.stderr, file=sys.stderr, end="")
# QEMU debug-exit returns (guest_value << 1) | 1.
sys.exit(0 if result.returncode == 1 and
         "ASTRA CSS SELFTEST PASSED" in result.stdout and
         "FAIL CSS:" not in result.stdout else 1)
