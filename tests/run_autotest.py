#!/usr/bin/env python3
"""Run one oscar64 autotest in 65816 native mode with 8-bit registers.

  run_autotest.py OSCAR64 -O2 file.c OUTDIR

Shows whether ordinary compiled code survives the switch, independent of k2lib.
Prints PASS, FAIL, SKIP (does not build this way) or LONG (step limit).
"""
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from run_emu import Fault, check_wrap, cpu65816  # noqa: E402

LIMIT = 6_000_000


class Ram:
    def __init__(self):
        self.m = bytearray(0x20000)

    def read8(self, a):
        if a > 0xFFFF:
            raise Fault(f'read ${a:06X}')
        return self.m[a]

    def write8(self, a, v):
        if a > 0xFFFF:
            raise Fault(f'write ${a:06X}')
        self.m[a] = v & 0xFF


def run(oscar, opt, src, out):
    base = os.path.join(out, os.path.basename(src).rsplit('.', 1)[0] + opt)
    r = subprocess.run([oscar, '-n', opt, '-tm=x16', '-tf=bin', f'-o={base}.bin', os.path.basename(src)],
                       cwd=os.path.dirname(src), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if r.returncode or not os.path.exists(base + '.bin'):
        return 'SKIP', 'does not build'
    objs = {m[2]: int(m[1], 16) for m in re.finditer(r'^([0-9a-f]{4}) - [0-9a-f]{4} : (\S+),', open(base + '.map').read(), re.M)}
    bus = Ram()
    image = open(base + '.bin', 'rb').read()
    start = objs['startup']
    bus.m[start:start + len(image)] = image
    bus.m[0xFFD2] = bus.m[0xFFE4] = bus.m[0xFFCF] = 0x60    # CHROUT and friends: rts
    cpu = cpu65816.CPU(bus)
    cpu.e, cpu.s, cpu.pc = 0, 0x01FD, start
    cpu.set_p(0x34)
    bus.m[0x1FE], bus.m[0x1FF] = 0xEF, 0xFF                 # returns to $FFF0
    bad = objs.get('exit')
    while cpu.count < LIMIT:
        if cpu.pc == 0xFFF0:
            code = bus.m[0x3B] | bus.m[0x3C] << 8
            return ('PASS', '') if code == 0 else ('FAIL', f'returned {code}')
        if cpu.pc == bad:
            return 'FAIL', 'called exit'
        check_wrap(cpu, bus.m)
        cpu.step()
    return 'LONG', ''


try:
    res, why = run(*sys.argv[1:5])
except (Fault, cpu65816.CPUError) as e:
    res, why = 'FAIL', str(e)
print(res, sys.argv[2], os.path.basename(sys.argv[3]), why)
