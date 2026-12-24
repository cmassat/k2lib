#!/usr/bin/env python3
"""Make a FAT32 card image for tests/filetest.c:  mkcard.py DIR [--mbr]

Writes DIR/card.img, DIR/expect.txt (one expected screen line per file) and
DIR/bad.txt (the card sector holding the start of k2coremgr.pgz), and
DIR/K2TEST.MP3, DIR/SONG.WAV and DIR/TESTCARD.K2P (also on the card).
The files have the names filetest.c asks for but made-up contents. One is
fragmented, and the directory runs over several clusters.
Needs mkfs.fat, mtools and Pillow.
"""
import binascii
import os
import random
import subprocess
import sys
import wave

d, mbr = sys.argv[1], '--mbr' in sys.argv
img, start = os.path.join(d, 'card.img'), 2048 if mbr else 0
os.makedirs(d, exist_ok=True)
rng = random.Random(2)
if os.path.exists(img):
    os.remove(img)
with open(img, 'wb') as f:
    f.truncate(start * 512 + (40 << 20))
subprocess.run(['mkfs.fat', '-F', '32', '-s', '4' if mbr else '1', f'--offset={start}', img],
               check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
if mbr:
    with open(img, 'r+b') as f:
        f.seek(0x1BE)
        f.write(bytes([0, 0, 0, 0, 0x0C, 0, 0, 0]) + start.to_bytes(4, 'little')
                + (40 << 11).to_bytes(4, 'little'))
        f.seek(510)
        f.write(b'\x55\xaa')
vol = f'{img}@@{start * 512}'


def put(name, data):
    path = os.path.join(d, 'tmp.bin')
    with open(path, 'wb') as f:
        f.write(data)
    subprocess.run(['mcopy', '-i', vol, path, '::' + name], check=True)
    os.remove(path)


# Holes of 3 sectors, then a file too big for any of them: fragmented.
for i in range(24):
    put(f'a long filler name number {i}.txt', b'x' * 1500)
for i in range(0, 24, 2):
    subprocess.run(['mdel', '-i', vol, f'::a long filler name number {i}.txt'], check=True)
with open(img, 'r+b') as f:     # FSInfo: look for free clusters from the start
    f.seek((start + 1) * 512 + 0x1EC)
    f.write((2).to_bytes(4, 'little'))
subprocess.run(['mmd', '-i', vol, '::Media', '::Media/deep folder'], check=True)
put('LOCKED.TXT', b'do not touch')
subprocess.run(['mattrib', '-i', vol, '+r', '::LOCKED.TXT'], check=True)
files = [('pollinator.pgz', 20001, 'POLLINATOR.PGZ'), ('wiznet.pgz', 1024, 'wiznet.pgz'),
         ('RUDOLPH.BLOB', 3333, 'rudolph.blob'),
         ('sam2695_blob_play.pgz', 513, 'sam2695_blob_play.pgz'),
         ('k2coremgr.pgz', 666, 'k2coremgr.pgz'), ('empty.k2t', 0, 'empty.k2t'),
         ('one.k2t', 1, 'one.k2t')]
# K2TEST.MP3: 4 s of well-formed 128 kbps, 44.1 kHz frame headers around noise.
mp3, owed = bytearray(), 0
for i in range(153):
    owed += 144 * 128000 % 44100
    pad, owed = owed >= 44100, owed % 44100
    mp3 += bytes([0xFF, 0xFB, 0x90 | pad << 1, 0x64]) + bytes(
        rng.randrange(255) for _ in range(413 + pad))
open(os.path.join(d, 'K2TEST.MP3'), 'wb').write(mp3)
put('K2TEST.MP3', mp3)
here = os.path.dirname(os.path.abspath(__file__))
png, pic = os.path.join(d, 'testcard.png'), os.path.join(d, 'TESTCARD.K2P')
subprocess.run([sys.executable, os.path.join(here, 'mktestcard.py'), png], check=True)
subprocess.run([sys.executable, os.path.join(here, '../tools/mkpic.py'), png, pic], check=True)
put('TESTCARD.K2P', open(pic, 'rb').read())
# A tune with a long rest, so that the player's 2-byte waits are used as well.
track = b'\0\xC0\x0B'
for k in range(16):
    note = 60 + (0, 4, 7, 12)[k % 4]
    track += b'\0' + bytes([0x90, note, 90]) + b'\0' + bytes([0x99, 42, 70])
    track += bytes([24, 0x80, note, 0]) + (b'\x8C\x40' if k == 7 else b'\0') + bytes([0x89, 42, 0])
track += b'\0\xFF\x2F\0'
mid, song = os.path.join(d, 'song.mid'), os.path.join(d, 'TUNE.BLOB')
with open(mid, 'wb') as f:
    f.write(b'MThd\0\0\0\6\0\0\0\1\0\x60MTrk' + len(track).to_bytes(4, 'big') + track)
subprocess.run([sys.executable, os.path.join(here, '../tools/smf2blob.py'), mid, '-o', song],
               check=True, stdout=subprocess.DEVNULL)
put('TUNE.BLOB', open(song, 'rb').read())
put('SONG.BLOB', open(song, 'rb').read())
# Songs for the OPL3: the example's, and one with what a player can trip over: OPL2 and
# OPL commands, other chips' commands, a data block, every kind of wait, no end mark.
subprocess.run([sys.executable, os.path.join(here, '../examples/opl/mkvgm.py'), os.path.join(d, 'SONG.VGM')],
               check=True)
put('SONG.VGM', open(os.path.join(d, 'SONG.VGM'), 'rb').read())
subprocess.run([sys.executable, os.path.join(here, '../examples/vgm/mkprelude.py'), os.path.join(d, 'PRELUDE.VGM')],
               check=True)
put('PRELUDE.VGM', open(os.path.join(d, 'PRELUDE.VGM'), 'rb').read())
vgm = bytearray(0x80)
for i in range(60):
    vgm += bytes([0x5E, 0x40, i, 0x5F, 0x43, i, 0x5A, 0x41, i, 0x5B, 0x42, i])
    vgm += b'\x61\0\0' + b'\x50\x9F' + b'\x4F\xFF' + b'\x52\x5E\x5F' + b'\xA0\x5E\x66' + b'\xC0\x66\x66\x66'
    vgm += b'\xE0\x5E\x66\x5E\x66' + b'\x31\x66' + b'\x80' + b'\x8F' + b'\x70' + b'\x7F'     # 32 samples
    if i == 30:
        vgm += b'\x67\x66\0' + (300).to_bytes(4, 'little') + b'\x5E' * 300
    vgm += (b'\x62' + b'\x61' + (703).to_bytes(2, 'little')) if i % 2 else (b'\x63' + b'\x61' + (556).to_bytes(2, 'little'))
tag = len(vgm)
vgm += b'Gd3 \0\1\0\0' + b'^\0' * 40
for at, v in ((0, 0x206D6756), (4, len(vgm) - 4), (8, 0x151), (0x14, tag - 0x14), (0x34, 0x4C), (0x50, 1)):
    vgm[at:at + 4] = v.to_bytes(4, 'little')
open(os.path.join(d, 'TEST.VGM'), 'wb').write(vgm)
put('TEST.VGM', vgm)
# Two seconds of 22,050 Hz, 16-bit mono.
with wave.open(os.path.join(d, 'SONG.WAV'), 'wb') as w:
    w.setparams((1, 2, 22050, 0, 'NONE', ''))
    w.writeframes(rng.randbytes(88200))
put('SONG.WAV', open(os.path.join(d, 'SONG.WAV'), 'rb').read())
with open(os.path.join(d, 'expect.txt'), 'w') as f:
    for name, n, asked in files:
        data = rng.randbytes(n)
        put(name, data)
        if name == 'k2coremgr.pgz':
            at = open(img, 'rb').read().index(data[:512])
            open(os.path.join(d, 'bad.txt'), 'w').write(str(at // 512))
        f.write(f'{asked}: {n} bytes, crc {binascii.crc_hqx(data, 0xFFFF):04x} ok\n')
# The same card with only 40,000 bytes free, for tests/writetest.c.
if not mbr:
    full = os.path.join(d, 'full.img')
    subprocess.run(['cp', '--sparse=always', img, full], check=True)
    room = subprocess.run(['mdir', '-i', vol, '::'], check=True, capture_output=True, text=True).stdout
    room = int(''.join(c for c in room.splitlines()[-2 if not room.splitlines()[-1].strip() else -1] if c.isdigit()))
    vol = full
    put('FILLER.BIN', bytes(room - 40000 - 40000 % 512))
    # Where the 30th cluster of the next new file will go, for a card that fails there.
    with open(img, 'rb') as f:
        boot = f.read(512)
        fat, per, length = int.from_bytes(boot[14:16], 'little'), boot[13], int.from_bytes(boot[36:40], 'little')
        f.seek(512 + 492)
        n, left = int.from_bytes(f.read(4), 'little'), 30
        f.seek(fat * 512)
        table = f.read(length * 512)
    while left:
        n += 1
        left -= not any(table[n * 4:n * 4 + 4])
    open(os.path.join(d, 'free.txt'), 'w').write(str(fat + boot[16] * length + (n - 2) * per))

    # Separate image so the graphics fixtures don't change directory tests.
    vol = os.path.join(d, 'images.img')
    subprocess.run(['cp', '--sparse=always', img, vol], check=True)
    beach = bytes([4]) * 64000
    put('BEACH.RAW', beach)
    put('FOREST', bytes([5]) * 64000)
    put('PIXELS.BMP', b'BM' + bytes(63998))
    put('TALL.DAT', bytes([7]) * 76800)
    sector = open(vol, 'rb').read().index(beach[:512]) // 512
    open(os.path.join(d, 'image-sector.txt'), 'w').write(str(sector))
