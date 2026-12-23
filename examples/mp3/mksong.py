#!/usr/bin/env python3
"""Make the original one-minute test song:  mksong.py [K2TEST.MP3]

A longer arrangement of the tune in ../music/mksongs.py, as a 128 kbps MP3 with
no headers. Written beside this script by default. Needs numpy and ffmpeg.
"""
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../music'))
from mksongs import BEAT, CHORDS, RATE, TUNE, tone  # noqa: E402

TURNS = 10          # times through the tune, 5.76 s each
LEAD = [(1, 0.22), (2, 0.08), (3, 0.03)]
BASS = [(1, 0.2), (2, 0.1), (3, 0.05)]
SOFT = [(1, 0.12), (2, 0.05), (3, 0.03)]


def audio():
    end = TURNS * len(TUNE) * BEAT
    out = np.zeros((int((end + 2.4) * RATE), 2))

    def put(at, sound, left, right):
        i = int(at * RATE)
        out[i:i + len(sound)] += np.outer(sound, (left, right))

    for turn in range(TURNS):
        part = turn % 4     # tune, tune an octave down, no tune, everything
        for i, note in enumerate(TUNE):
            at = (turn * len(TUNE) + i) * BEAT
            chord = CHORDS[i // 4]
            if part != 2:
                put(at, tone(note - (12 if part == 1 else 0), BEAT * 1.5, LEAD, 4), 0.5, 1)
            put(at, tone(chord[0] - (0 if i % 2 else 12), BEAT * 0.9, BASS, 3), 0.8, 0.8)
            if part >= 2:
                put(at + BEAT / 2, tone(chord[1 + i % 3] + 12, BEAT, SOFT, 5), 1, 0.4)
            if i % 4 == 0:
                for n in chord:
                    put(at, tone(n, BEAT * 4, SOFT, 1), 1, 0.6)
    for n in CHORDS[0] + (72,):
        put(end, tone(n, 2.2, SOFT, 1.5), 1, 1)
    return (out / abs(out).max() * 0.9 * 32767).astype('<i2')


def main():
    mp3 = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'K2TEST.MP3')
    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-f', 's16le', '-ar', str(RATE), '-ac', '2', '-i', '-',
                    '-b:a', '128k', '-write_xing', '0', '-id3v2_version', '0', mp3],
                   input=audio().tobytes(), check=True)


if __name__ == '__main__':
    main()
