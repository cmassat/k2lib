#!/usr/bin/env python3
"""Check what tests/writetest.c wrote:  checkcard.py KIND card.img writes.bin OUT.img

KIND is test, full, fails or cut. Puts the sectors of writes.bin on a copy of the image,
reads it with a FAT32 reader of its own, compares every file, and runs fsck.fat on it.
For cut it also stops after every single write, as if the power had gone, and checks
that each file is then an old or a new version, whole, and that no space is shared.
"""
import re
import subprocess
import sys

kind, card, writes, out = sys.argv[1:]
WANT = bytes((i * 7 + (i >> 8) * 13) & 255 for i in range(0x40000))


class Volume:
    def __init__(self, img, start):
        self.img, w = img, lambda at, n: int.from_bytes(img[start * 512 + at:start * 512 + at + n], 'little')
        self.per, self.fats, self.len = w(13, 1), w(16, 1), w(36, 4)
        self.fat = start + w(14, 2)
        self.data, self.root = self.fat + self.fats * self.len, w(44, 4)

    def chain(self, c):
        got = []
        while 2 <= c < 0x0FFFFFF8:
            if c in self.used:
                raise ValueError(f'cluster {c} is used twice')
            self.used.add(c)
            got.append(c)
            at = self.fat * 512 + c * 4
            c = int.from_bytes(self.img[at:at + 4], 'little') & 0x0FFFFFFF
            if c < 2 or 0x0FFFFFF0 <= c < 0x0FFFFFF8:
                raise ValueError(f'broken chain after {got[-1]}')
        return got

    def bytes(self, c):
        return b''.join(
                        bytes(self.img[(self.data + (n - 2) * self.per) * 512:(self.data + (n - 1) * self.per) * 512])
                        for n in self.chain(c))

    def tree(self):
        self.used = set()
        return dict(self.walk(self.root, ''))

    def walk(self, c, path):
        raw, long, total, shorts = self.bytes(c), {}, 0, set()
        for at in range(0, len(raw), 32):
            e = raw[at:at + 32]
            if e[0] == 0:
                if any(raw[at::32]):
                    raise ValueError(f'entries after the end of {path or "/"}')
                break
            if e[0] == 0xE5:
                long = {}
            elif e[11] == 15:
                if e[0] & 0x40:
                    long, total = {}, e[0] & 31
                long[e[0] & 31] = (e[1:11] + e[14:26] + e[28:32], e[13])
            else:
                s = 0
                for v in e[:11]:
                    s = ((s << 7 | s >> 1) & 255) + v & 255
                name = (e[:8].decode('latin1').rstrip() + '.' + e[8:11].decode('latin1').rstrip()).rstrip('.')
                if long and sorted(long) == list(range(1, total + 1)) and all(v[1] == s for v in long.values()):
                    name = b''.join(long[k][0] for k in sorted(long)).decode('utf-16le').split('\0')[0]
                long = {}
                if e[11] & 8 or e[:2] in (b'. ', b'..'):
                    continue
                if e[:11] in shorts:
                    raise ValueError(f'two short names {e[:11]} in {path or "/"}')
                shorts.add(e[:11])
                c, n = int.from_bytes(e[26:28] + e[20:22], 'little'), int.from_bytes(e[28:32], 'little')
                if e[11] & 16:
                    yield path + name + '/', None
                    yield from self.walk(c, path + name + '/')
                else:
                    data = self.bytes(c) if c else b''
                    if not n <= len(data) < n + self.per * 512:
                        raise ValueError(f'{path + name}: {n} bytes in {len(data)}')
                    yield path + name, data[:n]


def stop(why):
    print('BAD card:', why)
    sys.exit(1)


img = bytearray(open(card, 'rb').read())
start = int.from_bytes(img[0x1C6:0x1CA], 'little') if img[0x1C2] == 12 else 0
old = Volume(img, start).tree()
log = open(writes, 'rb').read()
log = [(int.from_bytes(log[i:i + 4], 'little'), log[i + 4:i + 516]) for i in range(0, len(log), 516)]
allowed = {'SAVE.DAT': (None, 9000, 12000), 'A new, long name.txt': (None, 700)}
for k, (n, data) in enumerate(log):
    if n < start:
        stop(f'write {k} to sector {n}, outside the volume')
    img[n * 512:n * 512 + 512] = data
    if kind == 'cut':
        try:
            now = Volume(img, start).tree()
        except ValueError as e:
            stop(f'power lost after write {k + 1} of {len(log)}: {e}')
        for name in now.keys() | old.keys() | allowed.keys():
            if name in allowed:
                if now.get(name) not in [None if n is None else WANT[:n] for n in allowed[name]]:
                    stop(f'power lost after write {k + 1}: {name} is damaged')
            elif now.get(name) != old.get(name):
                stop(f'power lost after write {k + 1}: {name} changed')

new = {'test': {
    'SAVE.DAT': 512, 'Big one.bin': 200000, 'My high scores.txt': 1024, 'lower.txt': 513, 'NODOT': 3,
    'exactly fifty-two characters, the longest it can.txt': 40, 'pieces.bin': 60 + 4 * 1770, 'Media/SAVE.DAT': 300,
    'Media/in the gap.txt': 77, 'Media/deep folder/Deep.txt': 600,
    **{f'Media/note number {i:02}.txt': 10 + i for i in range(40) if i not in (7, 8)}},
    'full': {'SMALL.DAT': 5000}, 'fails': {}, 'cut': {'A new, long name.txt': 700}}[kind]
want = dict(old)
want.update({k: WANT[:n] for k, n in new.items()})
try:
    got = Volume(img, start).tree()
except ValueError as e:
    stop(e)
for name in sorted(want.keys() | got.keys()):
    if name not in got or name not in want or got[name] != want[name]:
        stop(f'{name} is wrong: {len(got.get(name) or b"")} bytes, {len(want.get(name) or b"")} expected')
with open(out, 'wb') as f:
    f.write(img[start * 512:])
r = subprocess.run(['fsck.fat', '-n', '-v', out], capture_output=True, text=True)
if kind != 'fails' and (r.returncode or re.search('differ|wrong|orphan|reclaim|uninit', r.stdout, re.I)):
    stop('fsck.fat:\n' + r.stdout)
print(f'[PASS] card {kind}: {len(log)} writes, {len(new)} files right, {len(old)} untouched')
