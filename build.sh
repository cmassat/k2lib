#!/bin/sh
set -eu
# Build a C program against k2lib:  ./build.sh [-O2] path/to/program.c
# Output: build/NAME.pgz (or $K2_OUT/NAME.pgz).  Compiler: $OSCAR64, or the sibling oscar64 checkout.

root=$(cd "$(dirname "$0")" && pwd)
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
64tass -q -Wall -Wno-portable -b --list="$out/k2drv.lst" -o "$out/k2drv.bin" "$root/src/k2drv.asm"
for part in file mp3; do
    64tass -q -Wall -Wno-portable -b -Wno-strict-bool -Wno-implied-reg -D sd.SD_WAIT=1 --output-section=$part \
        --list="$out/k2$part.lst" -o "$out/k2$part.bin" "$root/src/k2file.asm"
done
"$OSCAR64" -n "$opt" -tm=x16 -tf=bin -i="$root/include" -i="$root/src" -i="$out" -o="$out/$name.bin" "$src"
python3 "$root/tools/check816.py" "$out/$name.asm"
python3 "$root/tools/mkpgz.py" "$out/$name.bin" "$out/k2drv.bin" "$out/$name.pgz"
echo "built $out/$name.pgz"
