#!/usr/bin/env python3
"""Make the original OPL3 song for opl.c:  mkvgm.py [SONG.VGM]

The tune in ../music/mksongs.py with bass, chords and drums, for the YMF262. It
loops: the first bar is played once. Written beside this script by default.
Needs numpy, only because mksongs.py does.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../music'))
sys.dont_write_bytecode = True
from mksongs import CHORDS, TUNE  # noqa: E402

BEAT = 735 * 22     # samples, whole frames
RATE = 14318180 / 288
# modulator, carrier (registers $20 $40 $60 $80 $E0), then $C0 with its speakers
LEAD = (0x01, 0x1A, 0xF2, 0x54, 0, 0x01, 0x06, 0xF2, 0x75, 0, 0x36)
BASS = (0x21, 0x16, 0xF4, 0x36, 0, 0x21, 0x04, 0xF5, 0x37, 0, 0x3A)
PAD = (0x21, 0x20, 0x62, 0x25, 1, 0x21, 0x12, 0x63, 0x26, 0, 0x34)
KICK = (0x00, 0x08, 0xF8, 0xF8, 0, 0x00, 0x00, 0xF7, 0xF8, 0, 0x3E)
HAT = (0x0F, 0x00, 0xF0, 0xF8, 3, 0x0C, 0x14, 0xFA, 0xFA, 0, 0x3E)
data = bytearray()


def write(reg, value):
    data.extend((0x5F if reg & 0x100 else 0x5E, reg & 255, value))


def base(v):
    return v if v < 9 else 0x100 + v - 9


def voice(v, sound):
    n = base(v) & 15
    op = (base(v) & 0x100) + n + n // 3 * 5
    for i, r in enumerate((0x20, 0x40, 0x60, 0x80, 0xE0)):
        write(op + r, sound[i])
        write(op + r + 3, sound[i + 5])
    write(base(v) + 0xC0, sound[10])


def key(v, note=None):
    if note is None:
        return write(base(v) + 0xB0, 0)
    f, block = 440 * 2 ** ((note - 69) / 12) * 2 ** 20 / RATE, 0
    while f >= 1023:
        f, block = f / 2, block + 1
    f = round(f)
    write(base(v) + 0xB0, 0)
    write(base(v) + 0xA0, f & 255)
    write(base(v) + 0xB0, 0x20 | block << 2 | f >> 8)


def wait(n):
    if n == 735:
        data.append(0x62)
    else:
        data.extend((0x61, n & 255, n >> 8))
    return n


def save(path, total, loop=None):
    """loop: where in the data it starts, and the samples before that"""
    data.append(0x66)
    head = bytearray(0x80)

    def put(at, value):
        head[at:at + 4] = value.to_bytes(4, 'little')

    head[:4] = b'Vgm '
    put(0x04, 0x80 + len(data) - 0x04)
    put(0x08, 0x151)
    put(0x18, total)
    if loop:
        put(0x1C, 0x80 + loop[0] - 0x1C)
        put(0x20, total - loop[1])
    put(0x34, 0x80 - 0x34)
    put(0x5C, 14318180)
    with open(path, 'wb') as f:
        f.write(head + data)


def main():
    write(0x105, 0)
    write(0x105, 1)
    write(0x01, 0x20)
    for v, sound in enumerate((LEAD, LEAD, BASS, KICK, HAT)):
        voice(v, sound)
    for v in (9, 10, 11):
        voice(v, PAD)
    total = again = 0
    for turn in range(3):
        for i, note in enumerate(TUNE):
            if turn == 0 and i == 4:
                again, before = len(data), total
            chord = CHORDS[i // 4]
            if i % 4 == 0:
                for v, n in zip((9, 10, 11), chord[1:]):
                    key(v, n)
            key(i & 1, note - (12 if turn == 1 else 0))
            key(2, chord[0] - (0 if i % 2 else 12))
            key(3, 36 if i % 2 == 0 else 31)
            key(4, 84)
            total += wait(BEAT // 2)
            key(4, 84)
            if turn == 2:
                key(1 - (i & 1), chord[1 + i % 3] + 12)
            total += wait(BEAT // 2 - 735)
            key(i & 1)
            total += wait(735)
    save(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'SONG.VGM'), total, (again, before))


if __name__ == '__main__':
    main()
