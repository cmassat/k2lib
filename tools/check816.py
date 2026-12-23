#!/usr/bin/env python3
"""Reject oscar64 listings containing code that is only right on a 6502.

A 6502 wraps zp,X at $FF and abs,X at $FFFF. A native-mode 65816 carries into
page 1 or bank 1 instead. oscar64 relies on the wrap in its -Os block copy.
Static: it sees an index only when it was loaded as a constant.
"""
import re
import sys

LINE = re.compile(r'^([0-9a-f]{4}) : ((?:[0-9a-f_]{2} ){3})')
ZPX = {0x14 + i for i in range(1, 0xF2, 0x20)} | {0x16, 0x36, 0x56, 0x76, 0xD6, 0xF6, 0xB4, 0x94}
ZPY = {0xB6, 0x96}
ABS_IDX = {0x19 + i for i in range(0, 0xE1, 0x20)} | {0x1D + i for i in range(0, 0xE1, 0x20)} \
    | {0x1E, 0x3E, 0x5E, 0x7E, 0xDE, 0xFE, 0xBC, 0xBE}
CHANGES_X = {0xAA, 0xA6, 0xAE, 0xB6, 0xBE, 0xBA}
CHANGES_Y = {0xA8, 0xA4, 0xAC, 0xB4, 0xBC}

bad, func, x, y = [], '', None, None
for line in open(sys.argv[1], errors='replace'):
    m = LINE.match(line)
    if not m:
        if re.match(r'[A-Za-z_]\S*:', line):
            func, x, y = line.split(':')[0], None, None
        continue
    b = [int(t, 16) for t in m[2].split() if t != '__']
    if not b or func == 'k2_driver':
        continue
    op = b[0]
    if op == 0xA2:
        x = b[1]
    elif op == 0xA0:
        y = b[1]
    if (op in ZPX and x is not None and b[1] + x > 0xFF
            or op in ZPY and y is not None and b[1] + y > 0xFF
            or op in ABS_IDX and len(b) == 3 and b[2] == 0xFF):
        bad.append(f'  {func}: {line.rstrip()}')
    if op in CHANGES_X:
        x = None
    if op in CHANGES_Y:
        y = None
if bad:
    sys.exit('check816: code relies on 6502 address wraparound (compiled for size?)\n' + '\n'.join(bad[:10]))
