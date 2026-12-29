#!/usr/bin/env python3
"""mousestream.py OUT: 1,200 mouse reports of a hand that draws, for run_emu.py's
--mouse-stream and tests/mousejump.c. Every byte counts: they end at 200, 100 in all."""
import random
import sys

rng = random.Random(7)
x, y, moves = 0, 0, []
for i in range(1199):
    dx, dy = rng.choice([(0, 1), (1, 1), (2, 0), (3, 3), (8, 8), (9, 8), (1, 0), (5, 9)])
    dx, dy = (dx if x < 60 else -dx if x > 260 else dx * rng.choice((1, -1)),
              dy if y < 40 else -dy if y > 180 else dy * rng.choice((1, -1)))
    x, y = x + dx, y + dy
    moves.append((dx, dy))
# From the middle (320, 240) in half pixels; the first ones move it to the start.
fix = (80 - x, -40 - y)
while fix != (0, 0):
    step = tuple(max(-9, min(9, v)) for v in fix)
    moves.append(step)
    fix = (fix[0] - step[0], fix[1] - step[1])
with open(sys.argv[1], 'wb') as f:
    for dx, dy in moves:            # left button held; dy is down here, up in a report
        f.write(bytes([9 | (dx < 0) << 4 | (dy > 0) << 5, dx & 255, -dy & 255]))
