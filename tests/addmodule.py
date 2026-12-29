#!/usr/bin/env python3
"""addmodule.py IN.pgz k2file.bin OUT.pgz: add the SD card module as a segment at $108000,
for a program built with K2_FILE_FAR. The module must not be in the program as well."""
import sys

pgz, module = (open(p, 'rb').read() for p in sys.argv[1:3])
if module in pgz:
    sys.exit('addmodule: the module is in the program already')
if pgz[-3:] != bytes(3):
    sys.exit('addmodule: the PGZ does not end with its start address')
segment = (0x108000).to_bytes(3, 'little') + len(module).to_bytes(3, 'little') + module
open(sys.argv[3], 'wb').write(pgz[:-6] + segment + pgz[-6:])
