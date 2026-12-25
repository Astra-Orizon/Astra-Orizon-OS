#!/usr/bin/env python3
"""Generate Astra's compact entity table from Chromium's checked-in data."""
import csv
import re
from pathlib import Path

root = Path(__file__).resolve().parents[2]
source = root / "chromium-src/third_party/blink/renderer/core/html/parser/html_entity_names.csv"
dest = root / "src/kernel/astra_html_entities.h"
entries = {}
with source.open(newline="") as handle:
    for row in csv.reader(handle):
        if len(row) != 2:
            continue
        name, value = row
        match = re.fullmatch(r"U\+([0-9A-Fa-f]+)", value)
        if not match:
            continue
        codepoint = int(match.group(1), 16)
        if 32 <= codepoint <= 126 or codepoint in (160, 169, 174, 215, 247):
            entries.setdefault(name.rstrip(";"), codepoint)

with dest.open("w") as handle:
    handle.write("/* Generated from Chromium html_entity_names.csv; do not edit. */\n")
    handle.write("#ifndef ASTRA_HTML_ENTITIES_H\n#define ASTRA_HTML_ENTITIES_H\n")
    handle.write("typedef struct { const char *name; unsigned short value; } astra_html_entity_t;\n")
    handle.write("static const astra_html_entity_t astra_html_entities[] = {\n")
    for name, codepoint in sorted(entries.items()):
        handle.write(f'    {{"{name}", {codepoint}}},\n')
    handle.write("};\n#define ASTRA_HTML_ENTITY_COUNT (sizeof(astra_html_entities) / sizeof(astra_html_entities[0]))\n#endif\n")
