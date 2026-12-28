#!/usr/bin/env python3
"""checkpage.py JOB OUT.png: check a print job from examples/printer, and draw its picture."""
import re
import sys

job = open(sys.argv[1], 'rb').read()
rows, p, text = [], 0, b''
while p < len(job):
    m = re.compile(rb'\x1b\*b(\d+)W').match(job, p)
    if m:
        rows.append(job[m.end():m.end() + int(m[1])])
        p = m.end() + int(m[1])
        continue
    text += job[p:p + 1]
    p += 1
uel = b'\x1b%-12345X'
bad = [why for why, no in (
    ('does not start or end as a print job', not (job.startswith(uel) and job.endswith(b'\f\x1bE' + uel))),
    (f'{len(rows)} rows', len(rows) != 480 or {len(r) for r in rows} != {80}),
    ('text', b'Hello World!' not in text or text.count(b'\f') != 1),
    ('the frame is not black', not rows or set(rows[0]) != {255}),
    ('white is not white', not rows or any(rows[6][2:78]))) if no]
print('page:', ', '.join(bad) or f'{len(job)} bytes, 640 x {len(rows)} dots')
if rows and len(sys.argv) > 2:
    from PIL import Image
    Image.frombytes('1', (640, len(rows)), bytes(255 - b for r in rows for b in r.ljust(80, b'\0')[:80])).save(sys.argv[2])
sys.exit(bool(bad))
