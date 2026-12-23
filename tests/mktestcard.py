#!/usr/bin/env python3
"""Draw the picture used by examples/picture:  mktestcard.py out.png"""
import colorsys
import sys

from PIL import Image, ImageDraw, ImageFont

im = Image.new('RGB', (320, 240), (24, 24, 32))
d = ImageDraw.Draw(im)
for x in range(0, 320, 20):
    d.line((x, 0, x, 239), fill=(60, 60, 72))
for y in range(0, 240, 20):
    d.line((0, y, 319, y), fill=(60, 60, 72))
d.rectangle((0, 0, 319, 239), outline=(255, 255, 255))
d.rectangle((8, 8, 311, 231), outline=(255, 60, 60))
bars = [(255, 255, 255), (255, 255, 0), (0, 255, 255), (0, 255, 0),
        (255, 0, 255), (255, 0, 0), (0, 0, 255), (0, 0, 0)]
for i, c in enumerate(bars):
    d.rectangle((40 + i * 30, 40, 69 + i * 30, 89), fill=c)
for x in range(240):
    d.line((40 + x, 95, 40 + x, 114), fill=(x * 255 // 239,) * 3)
    d.line((40 + x, 120, 40 + x, 139),
           fill=tuple(int(v * 255) for v in colorsys.hsv_to_rgb(x / 240, 1, 1)))
d.ellipse((60, 20, 260, 220), outline=(255, 255, 255))      # must look round
d.text((160, 170), 'K2LIB PICTURE', fill=(255, 255, 255), anchor='mm',
       font=ImageFont.load_default(24))
im.save(sys.argv[1])
