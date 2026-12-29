#!/bin/sh
set -eu
# oscar64 with K2_FILE_FAR: the SD card module is not in the program, but at $108000. For
# build.sh, as OSCAR64=tests/oscar64far.sh; then add the module with tests/addmodule.py.
compiler=${K2_OSCAR64:-$(dirname "$0")/../../oscar64/bin/oscar64}
[ -x "$compiler" ] || compiler=$(dirname "$0")/../../../oscar64/bin/oscar64
exec "$compiler" -dK2_FILE_FAR=1 -dK2_FILE_BYTES="$(wc -c <"$K2_OUT/k2file.bin" | tr -d ' ')" "$@"
