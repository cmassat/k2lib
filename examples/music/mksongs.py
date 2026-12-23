#!/usr/bin/env python3
"""Make original test songs for music.c:  mksongs.py DIR

Writes SONG.WAV (22.05 kHz, 16 bit, stereo), SONG.MP3 (128 kbps, no headers) and
SONG.BLOB (SAM2695), plus the SONG.MID it was made from. The WAV and MP3 say
which speaker is which: one beep on the left, two on the right, then a tune.
Needs numpy and ffmpeg.
"""
import os
import subprocess
import sys

import numpy as np

RATE = 44100
CHORDS = [(48, 60, 64, 67), (45, 57, 60, 64), (41, 57, 60, 65), (43, 59, 62, 67)]
TUNE = [76, 79, 84, 79, 72, 76, 81, 76, 77, 81, 84, 81, 79, 83, 86, 83]
BEAT = 0.36         # seconds


def tone(note, seconds, partials, decay):
    t = np.arange(int(seconds * RATE)) / RATE
    hz = 440 * 2 ** ((note - 69) / 12)
    wave_ = sum(a * np.sin(2 * np.pi * hz * k * t) for k, a in partials)
    edge = np.minimum(1, np.minimum(t / 0.005, (seconds - t) / 0.02))
    return wave_ * np.exp(-t * decay) * edge


def audio():
    out = np.zeros((int((2.4 + 16 * BEAT + 0.6) * RATE), 2))

    def put(at, sound, left, right):
        i = int(at * RATE)
        out[i:i + len(sound)] += np.outer(sound, (left, right))

    beep = tone(69, 0.3, [(1, 0.5)], 0)
    put(0.2, beep, 1, 0)
    put(1.0, beep, 0, 1)
    put(1.5, beep, 0, 1)
    for i, note in enumerate(TUNE):
        at = 2.4 + i * BEAT
        put(at, tone(note, BEAT * 1.5, [(1, 0.22), (2, 0.08), (3, 0.03)], 4), 0.5, 1)
        if i % 4 == 0:
            for note in CHORDS[i // 4]:
                put(at, tone(note, BEAT * 4, [(1, 0.12), (2, 0.05), (3, 0.03)], 1), 1, 0.6)
    return (np.clip(out, -1, 1) * 30000).astype('<i2')


def midi():
    """Piano, bass, strings and drums; 96 ticks to a beat, 120 beats a minute."""
    ev = []

    def note(at, length, ch, n, vel):
        ev.append((at, 1, bytes([0x90 | ch, n, vel])))
        ev.append((at + length, 0, bytes([0x80 | ch, n, 0])))

    for ch, program, pan in ((0, 0, 90), (1, 33, 64), (2, 48, 30)):
        ev.append((0, 0, bytes([0xB0 | ch, 10, pan])))
        ev.append((0, 0, bytes([0xC0 | ch, program])))
    for turn in range(2):
        for i, n in enumerate(TUNE):
            at = (turn * 16 + i) * 96
            chord = CHORDS[i // 4]
            note(at, 90, 0, n, 95)
            note(at, 44, 1, chord[0] - 12, 100)
            note(at + 48, 40, 1, chord[0], 80)
            note(at, 20, 9, 38 if i % 2 else 36, 100)
            note(at, 20, 9, 42, 70)
            note(at + 48, 20, 9, 42, 55)
            if i % 4 == 0:
                for c in chord[1:]:
                    note(at, 380, 2, c, 65)
    for n in CHORDS[0] + (72,):
        note(32 * 96, 280, 0, n, 95)
    track, last = bytearray(), 0
    for at, _, data in sorted(ev, key=lambda e: e[:2]):
        gap, last = at - last, at
        track += bytes([0x80 | gap >> 7, gap & 127]) if gap > 127 else bytes([gap])
        track += data
    track += b'\0\xFF\x2F\0'
    return b'MThd\0\0\0\6\0\0\0\1\0\x60MTrk' + len(track).to_bytes(4, 'big') + track


def main():
    d = sys.argv[1]
    os.makedirs(d, exist_ok=True)
    wav, mp3, mid, blob = (os.path.join(d, 'SONG.' + e) for e in ('WAV', 'MP3', 'MID', 'BLOB'))
    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y', '-f', 's16le', '-ar', str(RATE), '-ac', '2', '-i', '-',
                    '-b:a', '128k', '-write_xing', '0', '-id3v2_version', '0', mp3,
                    '-ar', str(RATE // 2), '-bitexact', wav], input=audio().tobytes(), check=True)
    with open(mid, 'wb') as f:
        f.write(midi())
    tool = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../tools/smf2blob.py')
    subprocess.run([sys.executable, tool, mid, '-o', blob], check=True)


if __name__ == '__main__':
    main()
