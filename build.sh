#!/bin/sh
set -eu
# Build a C program against k2lib:  ./build.sh [-O2] path/to/program.c
#   ./build.sh --prebuilt      after changing the assembly: renew prebuilt/ (needs 64tass)
# The 65816 drivers are assembled if 64tass is installed, else taken from prebuilt/.
# Output: build/NAME.pgz (or $K2_OUT/NAME.pgz).  Compiler: $OSCAR64, or the sibling oscar64 checkout.

root=$(cd "$(dirname "$0")" && pwd)
tass=${K2_TASS:-64tass}

assemble() {        # the 65816 drivers, into folder $1
    "$tass" -q -Wall -Wno-portable -b --list="$1/k2drv.lst" -o "$1/k2drv.bin" "$root/src/k2drv.asm"
    for part in file mp3; do
        "$tass" -q -Wall -Wno-portable -b -Wno-strict-bool -Wno-implied-reg -D sd.SD_WAIT=1 --output-section=$part \
            --list="$1/k2$part.lst" -o "$1/k2$part.bin" "$root/src/k2file.asm"
    done
}

if [ "${1:-}" = --prebuilt ]; then
    assemble "$root/prebuilt"
    exit
fi
opt=-O2
case "${1:-}" in -O*) opt=$1; shift ;; esac
case $opt in
    -O0|-O1|-O2|-O3) ;;
    *) echo "use -O0 to -O3: oscar64's -Os code is wrong on a native-mode 65816 (README.md)" >&2; exit 1 ;;
esac
src=${1:-$root/examples/hello/hello.c}
name=$(basename "$src"); name=${name%.*}
out=${K2_OUT:-$root/build}
if [ -z "${OSCAR64:-}" ]; then              # beside this folder, or further up
    OSCAR64=$root/../oscar64/bin/oscar64
    [ -x "$OSCAR64" ] || OSCAR64=$root/../../oscar64/bin/oscar64
fi

[ -x "$OSCAR64" ] || {
    echo "oscar64 not found at $OSCAR64" >&2
    echo "Build it (make -C .../oscar64/make compiler) or set OSCAR64=/path/to/oscar64" >&2
    exit 1
}

mkdir -p "$out"
if command -v "$tass" >/dev/null; then
    assemble "$out"
else
    echo "no 64tass: using the drivers in prebuilt/"
    cp "$root"/prebuilt/*.bin "$out/"
fi
"$OSCAR64" -n "$opt" -tm=x16 -tf=bin -i="$root/include" -i="$root/src" -i="$out" -o="$out/$name.bin" "$src"
python3 "$root/tools/check816.py" "$out/$name.asm"
python3 "$root/tools/mkpgz.py" "$out/$name.bin" "$out/k2drv.bin" "$out/$name.pgz"
echo "built $out/$name.pgz"
