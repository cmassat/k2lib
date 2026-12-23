#!/usr/bin/env python3
"""Wrap an oscar64 -tf=bin image (loaded at $2000) as a PGZ that starts there."""
import sys

LOAD = 0x2000


def main():
    if len(sys.argv) != 4:
        sys.exit('usage: mkpgz.py program.bin k2drv.bin program.pgz')
    image = open(sys.argv[1], 'rb').read()
    driver = open(sys.argv[2], 'rb').read()
    # The .bin has no load address of its own. If anything was linked below
    # the driver, the image would start there and everything would shift.
    if not image.startswith(driver):
        sys.exit('mkpgz: image does not begin with the driver; '
                 'is something placed below $2000?')
    if LOAD + len(image) > 0xC000:
        sys.exit('mkpgz: image runs past $BFFF')

    def u24(n):
        return n.to_bytes(3, 'little')

    with open(sys.argv[3], 'wb') as f:
        f.write(b'Z' + u24(LOAD) + u24(len(image)) + image + u24(LOAD) + u24(0))


main()
