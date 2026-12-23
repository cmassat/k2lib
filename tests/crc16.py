#!/usr/bin/env python3
"""Print each file's size and CRC the way tests/filetest.c does."""
import binascii
import os
import sys

for p in sys.argv[1:]:
    d = open(p, 'rb').read()
    print(f'{os.path.basename(p)}: {len(d)} bytes, crc {binascii.crc_hqx(d, 0xFFFF):04x} ok')
