#!/usr/bin/env python3
"""Make the song for vgm.c:  mkprelude.py [PRELUDE.VGM]

J. S. Bach, Prelude in C major, BWV 846 (1722, public domain), arranged for the
YMF262: voices 0 to 8 take turns with the broken chords, and 9 to 17 hold each
chord and its bass. Written beside this script by default. Needs numpy, only
because mksongs.py does.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../opl'))
sys.dont_write_bytecode = True
from mkvgm import key, save, voice, wait, write  # noqa: E402

STEP = 735 * 11     # a sixteenth note, in whole frames
HARP = (0x01, 0x1E, 0xF2, 0x43, 0, 0x01, 0x08, 0xF2, 0x54, 0, 0x36)
PAD = (0x21, 0x24, 0x42, 0x14, 0, 0x21, 0x14, 0x52, 0x15, 0, 0x32)
BASS = (0x21, 0x1C, 0x72, 0x24, 0, 0x21, 0x0C, 0x72, 0x25, 0, 0x34)
# One chord to a bar, played 1 2 3 4 5 3 4 5, twice
BARS = [
    (60, 64, 67, 72, 76), (60, 62, 69, 74, 77), (59, 62, 67, 74, 77), (60, 64, 67, 72, 76),
    (60, 64, 69, 76, 81), (60, 62, 66, 69, 74), (59, 62, 67, 74, 79), (59, 60, 64, 67, 72),
    (57, 60, 64, 67, 72), (50, 57, 62, 66, 72), (55, 59, 62, 67, 71), (55, 58, 64, 67, 73),
    (53, 57, 62, 69, 74), (53, 56, 62, 65, 71), (52, 55, 60, 67, 72), (52, 53, 57, 60, 65),
    (50, 53, 57, 60, 65), (43, 50, 55, 59, 65), (48, 52, 55, 60, 64), (48, 55, 58, 60, 64),
    (41, 53, 57, 60, 64), (42, 48, 57, 60, 63), (44, 53, 59, 60, 62), (43, 53, 55, 59, 62),
    (43, 52, 55, 60, 64), (43, 50, 55, 60, 65), (43, 50, 55, 59, 65), (43, 51, 57, 60, 66),
    (43, 52, 55, 60, 67), (43, 50, 55, 60, 65), (43, 50, 55, 59, 65), (36, 48, 55, 58, 64),
]
ENDING = [
    (36, 48, 53, 57, 60, 65, 60, 57, 60, 57, 53, 57, 53, 50, 53, 50),
    (36, 47, 67, 71, 74, 77, 74, 71, 74, 71, 67, 71, 62, 65, 64, 62),
]
LAST = (36, 48, 64, 67, 72)


def main():
    write(0x105, 0)
    write(0x105, 1)
    write(0x01, 0x20)
    for v in range(9):
        voice(v, HARP)
        voice(9 + v, PAD if v < 8 else BASS)
    total = turn = 0

    def hold(bar, chord):
        """Two sets of four voices, so that one chord fades under the next"""
        for i in range(4):
            key(9 + i + 4 * (bar & 1 ^ 1))
        for i, n in enumerate(chord):
            key(9 + i + 4 * (bar & 1), n)

    bars = [[c[i] for i in (0, 1, 2, 3, 4, 2, 3, 4)] * 2 for c in BARS] + ENDING
    held = [c[1:] for c in BARS] + [(48, 53, 57, 60), (47, 53, 55, 62)]
    for bar, notes in enumerate(bars):
        hold(bar, held[bar])
        key(17, notes[0])
        for n in notes:
            key(turn % 9, n)
            turn += 1
            total += wait(STEP)
    hold(len(bars), LAST[1:])
    key(17, LAST[0])
    for n in LAST:
        key(turn % 9, n)
        turn += 1
        total += wait(735 * 3)
    total += wait(735 * 80)
    for v in range(18):
        key(v)
    total += wait(735 * 60)
    save(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'PRELUDE.VGM'), total)


if __name__ == '__main__':
    main()
