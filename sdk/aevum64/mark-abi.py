import sys
from pathlib import Path

p = Path(sys.argv[1])
data = bytearray(p.read_bytes())

if len(data) < 64 or data[:6] != b"\x7fELF\x02\x01":
    raise SystemExit("Invalid x86-64 ELF container")

if int.from_bytes(data[18:20], "little") != 62:
    raise SystemExit("Invalid architecture")

data[7] = 255
data[8] = 1

p.write_bytes(data)

print("[OK] AevumOS ABI v1")
