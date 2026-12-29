#!/usr/bin/env python3
"""Run a k2lib PGZ on the 65816 core from ../smw and print its text screen.

  run_emu.py program.pgz [--frames N] [--expect TEXT]... [--reject TEXT]...

Models only what k2lib relies on: SRAM_EN, MOVE_IO, flash at $E000, the I/O
pages, and the start-of-frame interrupt. Any access that depends on a mode the
program has not switched on is an error. It is not a K2: no video, no timing.
"""
import argparse
from collections import deque
import os
import random
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.environ.get('K2_CPU_DIR', os.path.join(HERE, '../../smw/tools/emu')))
import cpu65816  # noqa: E402

TEXT, COLOR = 0x100000, 0x105000


class Fault(Exception):
    pass


class Card:
    """SPI side of an SDHC card backed by an image file, which is never changed:
    with `write`, the sectors written are kept in `log`. Without it a write is a fault."""

    def __init__(self, path, bad=(), write=False):
        self.write, self.log, self.new, self.block = write, [], {}, None
        self.f = open(path, 'rb')
        self.bad = set(bad)
        self.out, self.cmd, self.app, self.ready = deque(), None, False, 0
        self.reads = 0

    def byte(self, v, selected):
        if not selected:
            if self.block is not None:
                raise Fault('SD card deselected inside a write')
            self.cmd = None
            self.out.clear()
            return 0xFF
        r = self.out.popleft() if self.out else 0xFF
        if self.block is not None:          # after CMD24: idle bytes, $FE, 512 bytes, CRC
            if self.block or v == 0xFE:
                self.block.append(v)
            if len(self.block) == 515:
                bad = self.at in self.bad
                if not bad:
                    self.new[self.at] = bytes(self.block[1:513])
                    self.log.append((self.at, self.new[self.at]))
                self.out = deque([0xFF, 0xED if bad else 0xE5, *[0] * 9])
                self.block = None
            return r
        if self.cmd is None:
            if v & 0xC0 == 0x40:
                self.cmd = [v]
        else:
            self.cmd.append(v)
            if len(self.cmd) == 6:
                self.run(self.cmd[0] & 63, int.from_bytes(bytes(self.cmd[1:5]), 'big'))
                self.cmd = None
        return r

    def run(self, n, arg):
        app, self.app = self.app, False
        if n == 0:
            self.ready, reply = 0, [1]
        elif n == 8:
            reply = [1, 0, 0, 1, arg & 0xFF]
        elif n == 55:
            self.app, reply = True, [0 if self.ready > 2 else 1]
        elif n == 41 and app:
            self.ready += 1
            reply = [0 if self.ready > 2 else 1]
        elif n == 58:
            reply = [0, 0xC0, 0xFF, 0x80, 0]
        elif n == 24 and self.ready > 2 and self.write:
            self.at, self.block, reply = arg, [], [0]
        elif n == 13 and self.write:
            reply = [0, 0]
        elif n == 17 and self.ready > 2:
            self.reads += 1
            if arg in self.bad:
                reply = [0, 0xFF, 0x08]         # data error token
            else:
                self.f.seek(arg * 512)
                data = self.new.get(arg) or self.f.read(512).ljust(512, b'\0')
                reply = [0, 0xFF, 0xFE, *data, 0x12, 0x34]
        else:
            raise Fault(f'unexpected SD command {n}')
        self.out = deque([0xFF, *reply])


class Wifi:
    """A WizFi360 that knows one network. It starts as another program may leave it: in
    transparent mode, echo on, with a server. Its newest byte stays in the UART until
    another one follows, as on a K2. `sent` is what arrived over TCP."""
    SSID, PASSWORD = 'My "Net", a\\b', 'pa,ss"w\\rd'
    HOST = '"192.168.1.100",9100'
    # Printers with IPP: paper, resolutions, colours, how they answer
    IPP = {'"192.168.1.101",631': ('na_letter_8.5x11in', (300, 600), ('sgray_8', 'srgb_8'), 'chunked'),
           '"192.168.1.102",631': ('iso_a4_210x297mm', (600,), ('sgray_8',), 'closes'),
           '"192.168.1.103",631': ('na_letter_8.5x11in', (300,), ('sgray_8',), 'busy'),
           '"192.168.1.104",8631': ('na_letter_8.5x11in', (), (), 'chunked'),
           '"192.168.1.105",631': ('', (), (), '404'),
           '"192.168.1.106",631': ('', (), (), 'silent')}

    # What printers say to multicast DNS: (from which question on, message). Only those with
    # PWG raster and the path ipp/print count.
    QUESTION = b'K2\0\0\0\1\0\0\0\0\0\0\4_ipp\4_tcp\5local\0\0\x0c\0\1'

    @classmethod
    def mdns(cls, host, ip, printers, plain=False, broken=False):
        def name(text):
            return bytes([len(text)]) + text

        def record(owner, kind, data):
            return owner + bytes([0, kind, 0, 1, 0, 0, 0, 10]) + len(data).to_bytes(2, 'big') + data
        ptr, rest = b'', []
        tail = b'\4_IPP\4_tcp\5LOCAL\0' if plain else b'\xc0\x0c'
        for title, port, txt in printers:
            title = name(title.encode()) + tail
            ptr += record(tail, 12, title)
            rest += [record(title, 33, b'\0\0\0\0' + port.to_bytes(2, 'big') + name(host) + b'\5local\0'),
                     record(title, 16, b''.join(name(t) for t in txt))]
        rest.append(record(name(host) + b'\5local\0', 1, bytes(ip)))
        if plain:
            rest.reverse()
        if broken:                      # a name that points to itself
            at = 33 + len(ptr)
            rest = [record((0xC000 | at).to_bytes(2, 'big'), 33, b'\0' * 6 + b'\xc0\x0c')]
        head = b'K2\x84\0\0\1' + len(printers).to_bytes(2, 'big') + b'\0\0' + len(rest).to_bytes(2, 'big')
        return head + cls.QUESTION[12:] + ptr + b''.join(rest)

    @classmethod
    def printers(cls):
        pwg, rp, pad = b'pdl=image/jpeg,image/urf,image/pwg-raster', b'rp=ipp/print', [b'note=' + b'x' * 200] * 2
        return [(1, cls.mdns(b'INKY', (192, 168, 1, 101), [('Inky Colour 5100 [A1]', 631, [b'txtvers=1', pwg, rp, b'Color=T'] + pad)])),
                (1, cls.mdns(b'OLD', (192, 168, 1, 111), [('PCL Only', 631, [b'pdl=application/vnd.hp-PCL', rp])])),
                (1, cls.mdns(b'BAD', (192, 168, 1, 112), [('Broken', 631, [pwg, rp])], broken=True)),
                (2, cls.mdns(b'grey', (192, 168, 1, 102), [('Grey Laser', 631, pad + [rp, b'PDL=' + pwg[4:], b'Color=F'])], plain=True)),
                (2, cls.mdns(b'server', (192, 168, 1, 110), [('Caf\u00e9', 8631, [pwg, rp]),
                                                          ('Queue', 631, [pwg, b'rp=printers/queue'])]))]

    def __init__(self, bus):
        self.udp, self.asks, self.packet = False, 0, bytearray()
        self.bus, self.out, self.later = bus, deque(), []
        self.got, self.sent, self.log = bytearray(), bytearray(), []
        self.transparent = self.echo = self.server = self.mux = self.saved = self.auto = True
        self.joined, self.tcp, self.want, self.tries, self.busy = True, False, 0, 0, 1
        self.last = 0                   # frame of the last byte received
        self.ipp, self.asked = None, bytearray()

    def say(self, *lines, wait=0):
        data = ''.join('\r\n' + t + '\r\n' for t in lines).encode()
        self.later.append((self.bus.frame + wait, data))

    def tick(self):
        while self.later and self.later[0][0] <= self.bus.frame:
            self.out.extend(self.later.pop(0)[1])

    def empty(self):
        self.tick()
        return len(self.out) < 2

    def read(self):
        if self.empty():
            raise Fault('UART read while empty')
        return self.out.popleft()

    def write(self, v):
        gap, self.last = self.bus.frame - self.last, self.bus.frame
        if self.want and self.udp:
            self.packet.append(v)
            self.want -= 1
            if not self.want:
                self.say('Recv', 'SEND OK', wait=1)
                if self.packet != self.QUESTION:
                    raise Fault(f'unexpected UDP packet {bytes(self.packet)!r}')
                self.asks, self.packet = self.asks + 1, bytearray()
                for i, (first, data) in enumerate(self.printers()):
                    if self.asks >= first:
                        self.later.append((self.bus.frame + 2 + 2 * i, b'\r\n+IPD,%d:' % len(data) + data))
                self.later.sort(key=lambda e: e[0])
            return
        if self.want:
            self.sent.append(v)
            self.want -= 1
            if self.ipp:
                self.asked.append(v)
                if self.asked.endswith(b'\r\n0\r\n\r\n'):
                    self.answer()
            if not self.want:
                self.say('Recv', 'SEND OK', wait=1)
            return
        if self.transparent:
            self.got = bytearray() if gap > 60 else self.got
            self.got.append(v)
            self.quiet = self.bus.frame
            if self.got == b'+++':
                self.transparent, self.got = False, bytearray()
            return
        if self.echo:
            self.out.append(v)
        self.got.append(v)
        if v == 10:
            line, self.got = self.got.decode('latin1').strip(), bytearray()
            self.log.append(line)
            self.run(line)

    def answer(self):
        """What a printer says to a whole request, in packets that end anywhere"""
        paper, dpis, types, how = self.ipp
        body = self.asked[self.asked.index(b'\r\n\r\n') + 4:]
        at = body.index(b'\r\n') + 2
        op, self.asked = body[at + 2] << 8 | body[at + 3], bytearray()

        def attr(tag, name, value):
            return (bytes([tag]) + len(name).to_bytes(2, 'big') + name.encode() +
                    len(value).to_bytes(2, 'big') + value)
        status = 0x0507 if how == 'busy' and op == 2 else 0
        a = b'\x01\x01' + status.to_bytes(2, 'big') + b'\0\0\0\x01\x01' + attr(0x47, 'attributes-charset', b'utf-8')
        if op == 0x0B:
            a += b'\x04' + attr(0x34, 'a-collection', b'') + attr(0x4A, '', b'x' * 90)
            a += attr(0x44, 'media-default', b'iso_a5_148x210mm') + attr(0x44, 'media-ready', paper.encode())
            a += attr(0x44, '', b'iso_a6_105x148mm')
            for i, d in enumerate(dpis):
                name = '' if i else 'pwg-raster-document-resolution-supported'
                a += attr(0x32, name, d.to_bytes(4, 'big') * 2 + b'\x03')
            for i, c in enumerate(types):
                a += attr(0x44, '' if i else 'pwg-raster-document-type-supported', c.encode())
        a += b'\x03'
        if how == 'silent':
            return
        if how == '404':
            a = b'HTTP/1.1 404 Not Found\r\nContent-Length: 4\r\n\r\nOK\r\n'
        elif how == 'closes':
            a = b'HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n' % len(a) + a
        else:
            a = (b'HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nTRANSFER-Encoding: chunked\r\n\r\n' +
                 b''.join(b'%X\r\n%s\r\n' % (len(a[i:i + 77]), a[i:i + 77]) for i in range(0, len(a), 77)) + b'0\r\n\r\n')
        for i in range(0, len(a), 150):
            self.later.append((self.bus.frame + 2 + i // 150, b'\r\n+IPD,%d:' % len(a[i:i + 150]) + a[i:i + 150]))
        if how == 'closes':
            self.tcp, self.ipp = False, None
            self.say('CLOSED', wait=20)
        self.later.sort(key=lambda e: e[0])

    def join(self, text):
        parts, part, text = [], None, iter(text)
        for c in text:
            if part is None:
                part = '' if c == '"' else None
            elif c == '\\':
                part += next(text)
            elif c == '"':
                parts, part = parts + [part], None
            else:
                part += c
        self.joined = False
        bad = 3 if parts[0] != self.SSID else 2 if parts[1] != self.PASSWORD else 0
        if bad:
            self.say(f'+CWJAP_CUR:{bad}', '', 'FAIL', wait=90)
        else:
            self.joined = True
            self.say('WIFI CONNECTED', 'WIFI GOT IP', 'OK', wait=90)
        return not bad

    def run(self, c):
        ok = True
        if c == 'AT+RST':
            self.say('OK')
            self.say('ready', wait=60)
            self.echo, self.mux, self.server, self.tcp = True, False, False, False
            self.joined = self.saved and self.auto
            return
        if c[:9] == 'AT+CWJAP_' and c[12:13] == '=':
            if self.join(c[13:]) and c[9:12] == 'DEF':
                self.saved = True
            return
        if c == 'ATE0':
            self.echo = False
        elif c == 'AT+CWQAP':
            self.joined = self.tcp = False
            self.say('OK', 'WIFI DISCONNECT')
            return
        elif c.startswith('AT+CWAUTOCONN='):
            self.auto = c[-1] == '1'
        elif c == 'AT+CWJAP_CUR?':
            name = self.SSID.replace('\\', '\\\\').replace('"', '\\"').replace(',', '\\,')
            self.say(f'+CWJAP_CUR:"{name}","00:11:22:33:44:55",6,-50' if self.joined else 'No AP')
        elif c == 'AT+CIFSR':
            self.say(f'+CIFSR:STAIP,"{"192.168.1.42" if self.joined else "0.0.0.0"}"')
        elif c == 'AT+CIPSERVER=0':
            self.server = False
        elif c == 'AT+CIPMUX=0':
            ok = not self.server
            self.mux = not ok
        elif c == 'AT+CIPCLOSE':
            ok, self.tcp, self.udp = self.tcp, False, False
        elif c.startswith('AT+CIPSTART="TCP",'):
            self.tries += 1
            self.ipp, self.asked = self.IPP.get(c[18:]), bytearray()
            ok = self.tcp = self.joined and (c[18:] == self.HOST or bool(self.ipp)) and self.tries > 1
            if ok:
                self.say('CONNECT')
        elif c == 'AT+CIPSTART="UDP","224.0.0.251",5353':
            self.tries += 1
            ok = self.tcp = self.udp = self.joined and self.tries > 1
            if ok:
                self.say('CONNECT')
        elif c.startswith('AT+CIPSEND='):
            if self.busy:
                self.busy -= 1
                self.say('busy p...')
                return
            if self.tcp and 0 < int(c[11:]) <= 2048:
                self.want = int(c[11:])
                self.say('OK')
                self.later.append((self.bus.frame, b'> '))
                return
            ok = False
        elif c not in ('AT', 'AT+CIPMODE=0', 'AT+CIPCLOSE=5', 'AT+CWMODE_DEF=1', 'AT+CWMODE_CUR=1'):
            raise Fault(f'unexpected Wi-Fi command {c!r}')
        self.say('OK' if ok else 'ERROR')


class Bus:
    """The VS1053b is a sink: always ready, FIFO always empty. `sound` logs
    (frame, byte) for everything sent to it."""
    card = wifi = None
    frame = 0
    spi = 0xFF

    def __init__(self):
        rng = random.Random(816)
        # Power-on RAM is not zero; do not let a program rely on it.
        self.ram = bytearray(rng.randbytes(0x200000))
        self.io = bytearray(rng.randbytes(0x10000))
        self.flash = bytearray(rng.randbytes(0x2000))
        self.sprites2 = bytearray(rng.randbytes(0x200))     # 64-127, see where()
        self.lint, self.due = bytearray(3), float('inf')
        self.mem_ctrl = self.io_ctrl = 0
        self.io[0x166C:0x1670] = b'\xff' * 4
        self.io[0x1660:0x1664] = b'\xff' * 4
        self.io[0x16A7] = 0x11
        self.io[0x16A1] = 0x40          # as on a K2: SID stereo is off
        self.pc = 0
        self.sound = []
        self.opl, self.opl_reg = [], 0  # (frame, register, value)
        self.psg = []                   # (frame, byte)
        self.midi = []                  # (frame, byte)
        self.ps2 = [deque([0x1C, 0x1C]), deque()]       # left over from before the program ran
        self.ps2_reg = [0, 0]
        self.mouse, self.mouse_on = None, False         # its channel
        self.stream = deque()                           # (instruction, byte) still on the mouse's wire
        self.keys, self.matrix = deque(), bytearray(row << 4 if not n else 0
                                                    for row in range(8) for n in range(2))
        self.io[0x1C00] = self.io[0x1C01] = 0xFF

    def input(self, what, n, on):
        """key N up/down (K2Key numbers), or joystick port bit N (8+ = port 1)"""
        if what == 'ps2':               # N is a raw byte from the keyboard
            self.ps2[0].append(n)
            return
        if what == 'mouse':             # N is a raw byte; plugged in, it sends AA 00
            if self.mouse_on or n == 0xAA or not on:
                self.ps2[self.mouse].append(n)
            return
        if what == 'joy':
            reg, bit = 0x1C00 + (n >> 3), 1 << (n & 7)
            self.io[reg] = self.io[reg] & ~bit | (0 if on else bit)
            return
        at, bit = {64: (0, 1), 65: (12, 1)}.get(n, (n // 8 * 2 + 1, 1 << n % 8))
        self.matrix[at] = self.matrix[at] & ~bit | (bit if on else 0)
        self.keys.extend(self.matrix)

    def wire(self):
        while self.stream and self.stream[0][0] <= self.cpu.count:
            self.ps2[self.mouse].append(self.stream.popleft()[1])

    def where(self, a):
        flat, moved = self.mem_ctrl & 8, self.io_ctrl & 0x10
        bank = a >> 16
        if bank == 0:
            if 0xC000 <= a < 0xE000 and not moved and not self.io_ctrl & 4:
                page = (self.io_ctrl & 3) | (self.io_ctrl >> 1 & 4)
                return self.io, page * 0x2000 + (a & 0x1FFF)
            if a >= 0xE000 and not flat:
                return self.flash, a & 0x1FFF
            return self.ram, a
        if not flat:
            raise Fault(f'${a:06X} used before SRAM_EN')
        if bank == 0xF0:
            if not moved:
                raise Fault(f'${a:06X} used before MOVE_IO')
            if self.io_ctrl & 0x40 and 0xF01900 <= a < 0xF01B00:
                return self.sprites2, a - 0xF01900
            return self.io, a & 0xFFFF
        if a < len(self.ram):
            return self.ram, a
        raise Fault(f'${a:06X} is not mapped')

    def read8(self, a):
        if a == 0:
            return self.mem_ctrl
        if a == 1:
            return self.io_ctrl
        m, i = self.where(a)
        if m is self.io and i in (0x101A, 0x101B):
            return self.beam() >> 8 * (i & 1) & 0xFF
        if m is self.io and i in (0x1D00, 0x1D01):
            return self.spi if i & 1 else self.io[i] & 0x7F
        if self.stream and m is self.io and 0x1642 <= i <= 0x1644:
            self.wire()
        if m is self.io and i == 0x1644:
            return 0xFC | (not self.ps2[0]) | (not self.ps2[1]) << 1
        if m is self.io and i in (0x1642, 0x1643):      # one byte late, as on a K2
            ch, v = i - 0x1642, self.ps2_reg[i - 0x1642]
            if self.ps2[ch]:
                self.ps2_reg[ch] = self.ps2[ch].popleft()
            return v
        if m is self.io and i == 0x1D80 and self.wifi:
            return 4 | self.wifi.empty() << 1
        if m is self.io and i == 0x1D81 and self.wifi:
            return self.wifi.read()
        if m is self.io and i == 0x1DC1:
            return 0xFE | (not self.keys)
        if m is self.io and i == 0x1DC0:
            if not self.keys:
                raise Fault('keyboard FIFO read while empty')
            return self.keys.popleft()
        if m is self.io and i in (0x1622, 0x1DA4, 0x1DA5, 0x1700, 0x1704, 0x1705):
            return 0
        return m[i]

    def write8(self, a, v):
        v &= 0xFF
        if a == 0:
            self.mem_ctrl = v
            return
        if a == 1:
            self.io_ctrl = v
            return
        if a < 0x10 and not (self.mem_ctrl & 0x80 and a in (3, 15)):
            raise Fault(f'stray write to MMU register ${a:04X}')
        if 0x2000 <= a < 0x203C:
            raise Fault(f'write into the driver jump table at ${a:04X}')
        m, i = self.where(a)
        if m is self.flash:
            raise Fault(f'write to flash at ${a:04X}')
        if m is self.io and 0x1660 <= i < 0x1664:
            m[i] &= ~v & 0xFF           # write 1 to clear
            return
        if m is self.io and 0x1018 <= i < 0x101B:       # these read as the beam
            self.lint[i - 0x1018] = v
            self.arm()
            return
        if m is self.io and i == 0x1D01:
            self.spi = self.card.byte(v, self.io[0x1D00] & 1) if self.card else 0xFF
            return
        if m is self.io and i == 0x1640:
            for ch in range(2):
                if v & 0x10 << ch:
                    self.ps2[ch].clear()
                    self.ps2_reg[ch] = 0
                if v & (0x08 if ch else 0x02) and ch == self.mouse:
                    cmd = self.io[0x1641]
                    self.mouse_on |= cmd == 0xF4
                    self.ps2[ch].extend(b'\xfa\x00' if cmd == 0xF2 else b'\xfa')
        if m is self.io and i == 0x1D81 and self.wifi:
            self.wifi.write(v)
        if m is self.io and i == 0x1707:
            self.sound.append((self.frame, v))
        if m is self.io and i == 0x1DA1:
            self.midi.append((self.frame, v))
        if m is self.io and i in (0x1580, 0x1582):
            self.opl_reg = v | (i & 2) << 7
        if m is self.io and i == 0x1581:
            self.opl.append((self.frame, self.opl_reg, v))
        if m is self.io and i == 0x1608:
            self.psg.append((self.frame, v))
        m[i] = v
        if m is self.io and i == 0x1F00 and v & 0x80:
            self.dma(v)

    def beam(self):
        """525 rows from the start-of-frame interrupt, the picture from 45 on"""
        return self.cpu.count % self.steps * 525 // self.steps

    def arm(self):
        """instruction count at which the line interrupt comes. For row 0 that is at
        once in the vertical blank, not at the top of the picture (seen on a K2)"""
        row = self.lint[1] | (self.lint[2] & 15) << 8
        row = row + 45 if row else 1
        now = self.cpu.count
        self.due = now - now % self.steps + -(-row * self.steps // 525)
        if self.due <= now:
            self.due += self.steps
        if not self.lint[0] & 1 or row >= 525:
            self.due = float('inf')

    def dma(self, ctrl):
        """2D fill only, finished at once"""
        r = self.io[0x1F00:0x1F14]
        if ctrl != 0x87:
            raise Fault(f'DMA mode ${ctrl:02X} is not modelled')
        at, w, h, step = (int.from_bytes(r[a:b], 'little')
                          for a, b in ((8, 11), (12, 14), (14, 16), (18, 20)))
        if not w or not h or at < 0x40000 or at + step * (h - 1) + w > 0x100000:
            raise Fault(f'bad DMA fill: ${at:06X} {w}x{h}')
        for y in range(h):
            self.ram[at + y * step:at + y * step + w] = r[1:2] * w
        self.io[0x1F01] = 0             # reads back as status: not busy


ZPX = {op for op, (mn, mode) in cpu65816.OPS.items() if mode == 'dpx'}
ZPY = {op for op, (mn, mode) in cpu65816.OPS.items() if mode == 'dpy'}
ABSX = {op for op, (mn, mode) in cpu65816.OPS.items() if mode == 'absx'}
ABSY = {op for op, (mn, mode) in cpu65816.OPS.items() if mode == 'absy'}
DIY = {op for op, (mn, mode) in cpu65816.OPS.items() if mode == 'diy'}


def check_wrap(cpu, m):
    """Compiled code that would wrap on a 6502 does something else here."""
    op, lo = m[cpu.pc], m[cpu.pc + 1]
    if op in ZPX and lo + cpu.x > 0xFF or op in ZPY and lo + cpu.y > 0xFF:
        raise Fault('zero page index wraps')
    word = lo | m[(cpu.pc + 2) & 0xFFFF] << 8
    if op in ABSX and word + cpu.x > 0xFFFF or op in ABSY and word + cpu.y > 0xFFFF:
        raise Fault('absolute index wraps')
    if op in DIY and (m[lo] | m[(lo + 1) & 0xFF] << 8) + cpu.y > 0xFFFF:
        raise Fault('indirect index wraps')


def load(bus, path):
    d = open(path, 'rb').read()
    assert d[:1] == b'Z', 'not a PGZ'
    p, start = 1, None
    while p < len(d):
        a, n = (int.from_bytes(d[p + k:p + k + 3], 'little') for k in (0, 3))
        p += 6
        if n == 0:
            start = a
        bus.ram[a:a + n] = d[p:p + n]
        p += n
    return start


def vgm_writes(d):
    """(frame, register, value) for each OPL write in a VGM file"""
    def word(a):
        return int.from_bytes(d[a:a + 4], 'little')
    p, tag, t, out = 0x34 + word(0x34), word(0x14) + 0x14, 0, []
    end = tag if p < tag < len(d) else len(d)
    size = {3: 2, 4: 3, 5: 3, 0xA: 3, 0xB: 3, 0xC: 4, 0xD: 4, 0xE: 5, 0xF: 5}
    while p < end and d[p] != 0x66:
        c, n = d[p], 1
        if c in (0x5A, 0x5B, 0x5E, 0x5F):
            out.append((t / 735, d[p + 1] | (c == 0x5F) << 8, d[p + 2]))
            n = 3
        elif c == 0x61:
            t, n = t + int.from_bytes(d[p + 1:p + 3], 'little'), 3
        elif c in (0x62, 0x63):
            t += 735 if c == 0x62 else 882
        elif c == 0x67:
            n = 7 + word(p + 3)
        elif c >> 4 == 7:
            t += c - 0x6F
        elif c >> 4 == 8:
            t += c & 15
        elif c >> 4 in size:
            n = 2 if c in (0x4F, 0x50) else size[c >> 4]
        else:
            break                       # the driver ends the song here too
        p += n
    return out


def draw_line(bus, y, pix):
    """Add line y as VICKY would draw it now: background, bitmap, sprites"""
    row = bytearray(bus.ram[0x40000 + 320 * y:0x40000 + 320 * y + 320])
    regs = bus.io[0x1900:0x1B00] + bus.sprites2
    for n in reversed(range(128)):
        r = regs[8 * n:8 * n + 8]
        size = 32 - 8 * (r[0] >> 5 & 3)
        at, sx, sy = (int.from_bytes(r[a:b], 'little') for a, b in ((1, 4), (4, 6), (6, 8)))
        k = y - ((sy & 0x7FFF) - 32)
        if not r[0] & 1 or not 0 <= k < size:
            continue
        at += (size - 1 - k if sy >> 15 else k) * size
        for c in range(size):
            px = (sx & 0x7FFF) - 32 + (size - 1 - c if sx >> 15 else c)
            if 0 <= px < 320 and bus.ram[at + c]:
                row[px] = bus.ram[at + c]
    def rgb(a):
        return bytes(bus.io[a + k] for k in (2, 1, 0))
    colours = {v: rgb(0x3000 + 4 * v if v else 0x100D) for v in set(row)}
    for v in row:
        pix += colours[v]


def draw(bus, path):
    """Assumes sprite 0 is in front and that the sprite origin is 32, 32,
    and that map pixel 8, 0 is at the top left"""
    from PIL import Image
    pix = bytearray(bus.ram[0x40000:0x52C00])
    for m in (1, 0):
        r = bus.io[0x1200 + 12 * m:0x120C + 12 * m]
        cells, sx, sy = (int.from_bytes(r[a:b], 'little') for a, b in ((1, 4), (8, 10), (10, 12)))
        sx, sy = ((v >> 4) * 8 + (v & 7) for v in (sx, sy))
        sx += 8
        for k in range(320 * 240 if r[0] & 1 else 0):
            px, py = k % 320 + sx, k // 320 + sy
            c = cells + 2 * (py // 8 * r[4] + px // 8)
            t = bus.io[0x1280 + 4 * (bus.ram[c + 1] & 7):][:3]
            v = bus.ram[int.from_bytes(t, 'little') + 64 * bus.ram[c] + py % 8 * 8 + px % 8]
            if v:
                pix[k] = v
    for n in reversed(range(128)):
        r = (bus.io[0x1900:0x1B00] + bus.sprites2)[8 * n:8 * n + 8]
        size = 32 - 8 * (r[0] >> 5 & 3)
        at, x, y = (int.from_bytes(r[a:b], 'little') for a, b in ((1, 4), (4, 6), (6, 8)))
        fx, fy = ((size - 1) * (v >> 15) for v in (x, y))
        x, y = x & 0x7FFF, y & 0x7FFF
        for k in range(size * size if r[0] & 1 else 0):
            px, py = x - 32 + (fx - k % size if fx else k % size), y - 32 + (fy - k // size if fy else k // size)
            if 0 <= px < 320 and 0 <= py < 240 and bus.ram[at + k]:
                pix[py * 320 + px] = bus.ram[at + k]
    im = Image.frombytes('P', (320, 240), bytes(pix))
    im.putpalette(b''.join(bytes(bus.io[a + 2:a - 1 if a else None:-1])
                           for a in range(0x3000, 0x3400, 4)))
    im.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('pgz')
    ap.add_argument('--frames', type=int, default=400)
    ap.add_argument('--steps', type=int, default=3001, help='instructions per frame')
    ap.add_argument('--native-entry', action='store_true', help='enter in native 16-bit mode')
    ap.add_argument('--expect', action='append', default=[])
    ap.add_argument('--reject', action='append', default=[])
    ap.add_argument('--sd', help='SD card image')
    ap.add_argument('--writes', help='let the card be written, and keep the sectors in this file')
    ap.add_argument('--bad-sector', type=int, action='append', default=[])
    ap.add_argument('--wifi', help='connect a WizFi360, and keep what it is told to send in this file')
    ap.add_argument('--sound', help='the VS1053b must be sent exactly this file')
    ap.add_argument('--rate', type=int, default=16000, help='its bytes per second')
    ap.add_argument('--input', default='', help='FRAME:key|joy|ps2:N:0|1, comma separated')
    ap.add_argument('--mouse', type=int, help='PS/2 channel with a mouse, for FRAME:mouse:BYTE:1 in --input')
    ap.add_argument('--mouse-stream', help='FRAME:FILE: from then on 3-byte reports, 100 a second, bytes 1 ms apart')
    ap.add_argument('--psg', help='HZ@FRAMES,... voice 0 must play these notes')
    ap.add_argument('--midi', help='this song must be sent to the synth, on time')
    ap.add_argument('--vgm', help='this song must be sent to the OPL3, on time')
    ap.add_argument('--voices', help='A-B: only these OPL3 voices may start notes, and some must')
    ap.add_argument('--opl', action='append', default=[], help='REG=VALUE in hex: an OPL3 register at the end')
    ap.add_argument('--io', action='append', default=[], help='ADDR=VALUE in hex: an I/O byte at the end')
    ap.add_argument('--picture', help='must end showing exactly this .k2p file')
    ap.add_argument('--save', help='write the bitmap and its colours to this .k2p file')
    ap.add_argument('--png', help='draw the bitmap and sprites as an image (needs Pillow)')
    ap.add_argument('--beam', type=int, help='draw this frame line by line; pure red in it is a fault')
    ap.add_argument('--quiet', action='store_true')
    o = ap.parse_args()

    bus = Bus()
    bus.mouse = o.mouse
    bus.wifi = Wifi(bus) if o.wifi else None
    if o.sd:
        bus.card = Card(o.sd, o.bad_sector, bool(o.writes))
    events = {}
    for e in filter(None, o.input.split(',')):
        at, what, n, on = e.split(':')
        events.setdefault(int(at), []).append((what, int(n), int(on)))
    if o.mouse_stream:
        at, path = o.mouse_stream.split(':', 1)
        rng, start = random.Random(1), int(at) * o.steps
        data = open(path, 'rb').read()
        for k in range(0, len(data), 3):
            t = start + int(o.steps * .6 * (k // 3)) + rng.randrange(o.steps // 10)
            for n in range(3):
                bus.stream.append((t + n * o.steps * 6 // 100, data[k + n]))
    cpu = cpu65816.CPU(bus)
    bus.cpu, bus.steps = cpu, o.steps
    seen = bytearray()
    cpu.pc = load(bus, o.pgz)
    cpu.s = 0x01F3
    if o.native_entry:
        cpu.e, cpu.d, cpu.s = 0, 0x1234, 0x5678
        cpu.set_p(0x04)
    state, frame, low, irqs = 'ran out of frames', 0, 0xFFFF, 0
    try:
        while frame < o.frames:
            pc = cpu.pc
            if 0x4000 <= pc < 0xC000:
                check_wrap(cpu, bus.ram)
            cpu.step()
            if cpu.s >= 0x1000:
                low = min(low, cpu.s)
            if cpu.pc == pc and bus.ram[pc] == 0x80:
                state = 'halted'
                break
            if cpu.count % o.steps == 0:
                frame += 1
                bus.frame = frame
                for what, n, on in events.get(frame, ()):
                    bus.input(what, n, on)
                bus.io[0x1660] |= 1
            if frame == o.beam and len(seen) < 960 * 240 and bus.beam() >= 45 + len(seen) // 480:
                draw_line(bus, len(seen) // 960, seen)
            if cpu.count >= bus.due:
                bus.io[0x1660] |= 2
                bus.due += o.steps
            if not cpu.e and not cpu.p & 4 and bus.io[0x1660] & ~bus.io[0x166C] & 0xFF:
                irqs += 1
                cpu.interrupt(bus.ram[0xFFEE] | bus.ram[0xFFEF] << 8)
    except (Fault, cpu65816.CPUError) as e:
        state = f'FAULT at ${cpu.pbr:02X}:{cpu.pc:04X}: {e}'

    rows = [''.join(chr(c) if 32 <= c < 127 else '?' for c in
                    bus.ram[TEXT + r * 160:TEXT + r * 160 + 160:2]).rstrip() for r in range(60)]
    screen = '\n'.join(rows).rstrip()
    if not o.quiet:
        print(screen)
    ok = not state.startswith('FAULT')
    if o.wifi:
        open(o.wifi, 'wb').write(bus.wifi.sent)
    if o.writes:
        with open(o.writes, 'wb') as f:
            for n, data in bus.card.log:
                f.write(n.to_bytes(4, 'little') + data)
    for t in o.expect:
        if t not in screen:
            ok = False
            print('missing:', t)
    for t in o.reject:
        if t in screen:
            ok = False
            print('unwanted:', t)
    for e in o.io:
        a, v = (int(t, 16) for t in e.split('='))
        if bus.io[a & 0xFFFF] != v:
            ok = False
            print(f'I/O ${a:04X} is ${bus.io[a & 0xFFFF]:02X}, not ${v:02X}')
    if o.midi:
        d, p, at, want = open(o.midi, 'rb').read(), 7, 0, []
        while p < len(d):
            gap, p = d[p], p + 1
            if gap == 255:
                gap, p = d[p] | d[p + 1] << 8, p + 2
            n, at, p = d[p] | d[p + 1] << 8, at + gap, p + 2
            want += [(at, v) for v in d[p:p + n]]
            p += n
        sent, body = bytes(v for _, v in bus.midi), bytes(v for _, v in want)
        k = sent.find(body)
        if k < 0:
            ok = False
            print(f'MIDI data differs: {len(sent)} bytes sent, {len(body)} expected')
        else:
            late = [f - w for (f, _), (w, _) in zip(bus.midi[k:], want)]
            print(f'midi: {len(body)} bytes over {want[-1][0]} frames, timing spread {max(late) - min(late)}')
            if max(late) - min(late) > 1:
                ok = False
                print('MIDI timing is wrong')
    regs = {r: v for _, r, v in bus.opl}
    for e in o.opl:
        r, v = (int(t, 16) for t in e.split('='))
        if regs.get(r) != v:
            ok = False
            print(f'OPL register ${r:03X} is {regs.get(r)}, not {v}')
    if o.voices:
        a, b = map(int, o.voices.split('-'))
        used = {(r & 15) + (9 if r > 255 else 0) for _, r, v in bus.opl if 0xB0 <= r & 255 <= 0xB8 and v & 0x20}
        if not used or min(used) < a or max(used) > b:
            ok = False
            print(f'OPL voices used: {sorted(used)}, not within {o.voices}')
    if o.vgm:
        want = vgm_writes(open(o.vgm, 'rb').read())
        sent, body = [w[1:] for w in bus.opl], [w[1:] for w in want]
        k = next((k for k in range(len(sent) - len(body) + 1) if sent[k] == body[0]
                  and sent[k:k + len(body)] == body), -1)
        if k < 0:
            ok = False
            print(f'VGM data differs: {len(sent)} writes sent, {len(body)} expected')
        else:
            late = [f - w for (f, *_), (w, *_) in zip(bus.opl[k:], want)]
            print(f'vgm: {len(body)} writes over {want[-1][0]:.0f} frames, timing spread {max(late) - min(late):.2f}')
            if max(late) - min(late) > 2:
                ok = False
                print('VGM timing is wrong')
    if o.psg:
        notes, low4, tone = [], 0, 0
        for at, v in bus.psg + [(frame, 0x9F)]:
            if v & 0xF0 == 0x80:
                low4 = v & 15
            elif not v & 0x80:          # the only two-byte command on voice 0..2
                if voice == 0:
                    tone = round(111861 / (v << 4 | low4))
            elif v & 0xF0 == 0x90:
                if notes and notes[-1][2] is None:
                    notes[-1][2] = at
                if v & 15 != 15:
                    notes.append([tone, at, None])
            if v & 0x80:
                voice = v >> 5 & 3
        for want, (hz, a, b) in zip(o.psg.split(','), notes + [(0, 0, 0)] * 99):
            f, n = map(int, want.split('@'))
            if abs(hz - f) > f / 50 or abs(b - a - n) > 1:
                ok = False
                print(f'PSG: expected {want}, got {hz}@{b - a}')
    if o.sound:
        want = open(o.sound, 'rb').read()
        if bytes(v for _, v in bus.sound) != want:
            ok = False
            print(f'sound data differs: {len(bus.sound)} bytes sent, {len(want)} expected')
        elif bus.sound:
            first, worst = bus.sound[0][0], 0
            # 2,048 bytes go out at once; after that, never far from the clock
            for k in range(2048, len(want), 97):
                due = 2048 + (bus.sound[k][0] - first) * o.rate / 60
                worst = max(worst, abs(k - due))
            print(f'sound: {len(want)} bytes over {bus.sound[-1][0] - first} frames, '
                  f'at most {worst:.0f} bytes off the clock')
            if worst > 4 * o.rate / 60 + 512:
                ok = False
                print('pacing is wrong')
    shown = bytes(bus.io[0x3000:0x3400] + bus.ram[0x40000:0x52C00])
    if o.save:
        open(o.save, 'wb').write(shown)
    if o.beam:
        from PIL import Image
        im = Image.frombytes('RGB', (320, 240), bytes(seen))
        red = sum(im.getpixel((k % 320, k // 320)) == (255, 0, 0) for k in range(76800))
        print(f'beam: {red} red pixels')
        ok = ok and not red
        if o.png:
            im.save(o.png)
    elif o.png:
        draw(bus, o.png)
    if o.picture:
        if shown != open(o.picture, 'rb').read():
            ok = False
            print('picture differs')
        if bus.io[0x100D:0x1010] != shown[:3]:
            ok = False
            print('background is not colour 0')
        if bus.io[0x1000] != 0x3C or bus.io[0x1300] or bus.io[0x1001] & 0xC1 \
                or bytes(bus.io[0x1100:0x1104]) != b'\x01\x00\x00\x04' or bytes(bus.io[0x1002:0x1004]) != b'\x54\0':
            ok = False
            print('bitmap mode registers are wrong')
    elif o.beam:
        pass                            # it need not end with text
    elif bus.io[0x1300] != 1 or bytes(bus.io[0x1304:0x1307]) != b'\x00\x00\x10' \
            or bytes(bus.io[0x1308:0x130B]) != b'\x00\x50\x10' or bus.io[0x1000] != 1:
        ok = False
        print('text mode registers are wrong')
    font = open(os.path.join(HERE, '../src/font8x8.fnt'), 'rb').read()
    if bus.io[0xA000:0xA800] != font:
        ok = False
        print('font not loaded')
    print(f"[{'PASS' if ok else 'FAIL'}] {os.path.basename(o.pgz)}: {state}, "
          f'{cpu.count} instructions, {irqs} interrupts, stack low ${low:04X}')
    sys.exit(not ok)


if __name__ == "__main__":
    main()
