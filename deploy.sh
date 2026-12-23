#!/bin/sh
set -eu
# Upload build/NAME.pgz into RAM and run it:  ./deploy.sh [NAME] [/dev/ttyUSBn]
# Installs nothing. The board stays on the RAM boot LUT afterwards; restore it
# with fnxmgr.py --boot FLASH.

cd "$(dirname "$0")"
name=hello
case "${1:-}" in ''|/dev/*) ;; *) name=$1; shift ;; esac
exec ../Core2Test/tools/fnx_deploy.sh --pgz "build/$name.pgz" "$@"
