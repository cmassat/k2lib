#!/usr/bin/env python3
"""Convert an image for load_picture():  mkpic.py photo.png PHOTO.K2P

Fits it inside 320x240 on black and picks its best 256 colours.
Output: 256 palette entries (B, G, R, 0), then 76,800 pixels. Needs Pillow.
"""
import sys

from PIL import Image, ImageOps

if len(sys.argv) != 3:
    sys.exit(__doc__)
im = ImageOps.exif_transpose(Image.open(sys.argv[1])).convert('RGB')
im = ImageOps.pad(im, (320, 240), Image.Resampling.LANCZOS, color=(0, 0, 0))
im = im.quantize(256, Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
pal = (im.getpalette() + [0] * 768)[:768]
with open(sys.argv[2], 'wb') as f:
    for i in range(0, 768, 3):
        f.write(bytes([pal[i + 2], pal[i + 1], pal[i], 0]))
    f.write(im.tobytes())
