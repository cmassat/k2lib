#!/usr/bin/env python3
"""checkipp.py SENT OUT [test]: take the IPP print jobs out of what went over TCP, check
their form strictly, and draw each page as OUT-1.png, ... With a number, also check that the
pages are those of that PART of tests/ipptest.c."""
import sys


def jobs(data):
    """The body of each HTTP request"""
    p = 0
    while p < len(data):
        end = data.index(b'\r\n\r\n', p)
        head = data[p:end].decode()
        assert head.startswith('POST /ipp/print HTTP/1.1\r\nHost: ') and 'chunked' in head, head
        p, body = end + 4, b''
        while True:
            end = data.index(b'\r\n', p)
            n, p = int(data[p:end], 16), end + 2
            assert data[p + n:p + n + 2] == b'\r\n', 'chunk length'
            body += data[p:p + n]
            p += n + 2
            if not n:
                break
        yield body


def attributes(body):
    p, got, name = 8, {}, ''
    while body[p] != 3:
        if body[p] < 0x10:
            p += 1
            continue
        n = int.from_bytes(body[p + 1:p + 3], 'big')
        name, p = body[p + 3:p + 3 + n].decode() or name, p + 3 + n
        n = int.from_bytes(body[p:p + 2], 'big')
        got.setdefault(name, []).append(body[p + 2:p + 2 + n].decode())
        p += 2 + n
    return got, body[p + 1:]


def pages(doc):
    assert doc[:4] == b'RaS2', 'no sync word'
    p = 4
    while p < len(doc):
        h, p = doc[p:p + 1796], p + 1796
        def i(at): return int.from_bytes(h[at:at + 4], 'big')
        assert h[:10] == b'PwgRaster\0' and len(h) == 1796, 'page header'
        dpi, w, rows, n = i(276), i(372), i(376), i(420)
        assert (i(280), i(384), i(388), i(392), i(400)) == (dpi, 8, 8 * n, n * w, {1: 18, 3: 19}[n]), 'header fields'
        assert abs(i(352) - w * 72 / dpi) < 1 and abs(i(356) - rows * 72 / dpi) < 1, 'page size'
        out = []
        while len(out) < rows:
            again, p, row = doc[p] + 1, p + 1, b''
            while len(row) < n * w:
                c, p = doc[p], p + 1
                assert c != 128
                if c < 128:
                    row, p = row + doc[p:p + n] * (c + 1), p + n
                else:
                    row, p = row + doc[p:p + n * (257 - c)], p + n * (257 - c)
            assert len(row) == n * w, 'row too long'
            out += [row] * again
        assert len(out) == rows, 'too many rows'
        yield dpi, w, rows, n, h[1732:].rstrip(b'\0').decode(), out


def main():
    from PIL import Image
    found = []
    for body in jobs(open(sys.argv[1], 'rb').read()):
        a, doc = attributes(body)
        op = int.from_bytes(body[2:4], 'big')
        assert op in (2, 11) and a['attributes-charset'] == ['utf-8'], op
        if op == 11:
            assert not doc and len(a['requested-attributes']) == 4
            continue
        assert a['document-format'] == ['image/pwg-raster']
        for page in pages(doc):
            dpi, w, rows, n, media, out = page
            assert a['media'] == [media]
            found.append((a['printer-uri'][0], page))
            im = Image.frombytes('RGB' if n == 3 else 'L', (w, rows), b''.join(out))
            im.save(f'{sys.argv[2]}-{len(found)}.png')
        print(f'job: {len(doc)} bytes')
    print('pages:', [(u.split('/')[2], *p[:5]) for u, p in found])
    part = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    if part:
        letter = 'na_letter_8.5x11in'
        assert [(u, *p[:5]) for u, p in found] == {
            1: [('ipp://192.168.1.103:631/ipp/print', 300, 2550, 3300, 1, letter)],
            2: [('ipp://192.168.1.101:631/ipp/print', 300, 2550, 3300, 3, letter)] * 2,
            4: [('ipp://192.168.1.101:631/ipp/print', 300, 2550, 3300, 3, letter)],     # examples/find
            3: [('ipp://192.168.1.102:631/ipp/print', 600, 4960, 7016, 1, 'iso_a4_210x297mm')]}[part], 'other pages'
        out = found[0][1][5]
    if part == 2:
        white, red, cyan = b'\xff' * 3, b'\xff\0\0', b'\0\xff\xff'
        def at(x, y): return out[y][3 * x:3 * x + 3]
        assert {at(x, y) for x in range(315, 411) for y in range(150, 230)} == {white, red}, 'red letters'
        top = 150 + 100 + 50                # margin, a line of size 2, an empty one
        assert at(314, top) == at(315, top - 1) == at(315 + 640, top) == at(315, top + 480) == white, 'bitmap edge'
        assert at(315, top) == at(634, top + 239) == cyan and at(635, top) == at(954, top + 479) == red, 'bitmap'
    if part == 4:
        inks = {r[x:x + 3] for r in out for x in range(0, len(r), 3)}
        assert inks == {b'\xff' * 3, b'\0' * 3, b'\xc8\0\0', b'\0\x8c\0', b'\0\0\xc8'}, inks
    if part == 3:
        left = (4960 // 2 - 1920) // 2 * 2
        assert set(b''.join(out)) == {255, 76}, 'grey of red'
        dark = [y for y, r in enumerate(out) if min(r) < 255]
        assert min(dark) >= 300 and max(dark) < 300 + 200, 'two lines'
        assert all(r[:left] == b'\xff' * left and r[left + 3840:] == b'\xff' * (4960 - left - 3840) for r in out), 'margins'
        assert any(min(r[left + 48:]) == 255 for r in out[400:480] if min(r) < 255), 'the 81st letter'

if __name__ == '__main__':
    main()
