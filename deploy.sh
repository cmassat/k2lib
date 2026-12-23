#!/bin/sh
set -eu
# Load a program into the K2's RAM over the USB debug port and run it:
#   ./deploy.sh [NAME or path/to/program.pgz] [/dev/ttyUSBn]
#   ./deploy.sh --flash [/dev/ttyUSBn]      boot from flash (BASIC) again
#
# NAME means build/NAME.pgz, and the default is hello. Nothing is installed, but
# the K2 keeps booting from RAM until --flash and a power cycle.
#
# Needs FoenixMgr (https://github.com/pweingar/FoenixMgr) and pyserial. It is
# looked for beside this folder; otherwise set FNXMGR=/path/to/fnxmgr.py.
# K2_PORT sets the default port.

root=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
port=${K2_PORT:-/dev/ttyUSB2}
what=hello
for a in "$@"; do
    case $a in /dev/*) port=$a ;; *) what=$a ;; esac
done

if [ -z "${FNXMGR:-}" ]; then
    for f in "$root/../FoenixMgr" "$root/../../FoenixMgr"; do
        [ -f "$f/FoenixMgr/fnxmgr.py" ] && FNXMGR=$f/FoenixMgr/fnxmgr.py && break
    done
fi
[ -f "${FNXMGR:-}" ] || { echo "FoenixMgr not found: set FNXMGR=/path/to/fnxmgr.py" >&2; exit 1; }
[ -e "$port" ] || { echo "no $port: is the K2 on and its debug USB cable connected?" >&2; exit 1; }

# FoenixMgr takes its settings from the folder named in FOENIXMGR.
fnx() { FOENIXMGR="$root/tools" python3 "$FNXMGR" --port "$port" "$@"; }

if [ "$what" = --flash ]; then
    fnx --boot FLASH
    exit
fi
case $what in *.pgz) pgz=$what ;; *) pgz=$root/build/$what.pgz ;; esac
[ -f "$pgz" ] || { echo "$pgz does not exist: run build.sh first" >&2; exit 1; }
fnx --boot RAM
fnx --run-pgz "$pgz"
