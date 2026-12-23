#!/bin/sh
set -eu
# Build and emulate the self test and hello at every supported optimization
# level, in parallel. The file test runs on card images with and without a
# partition table, with a bad sector, and with no card. Needs mkfs.fat, mtools,
# and the 65816 core in ../../smw/tools/emu (or
# K2_CPU_DIR). Also checks that -Os and wraparound code are refused.
cd "$(dirname "$0")/.."

one() {
    opt=$1; K2_OUT=$PWD/build/test$opt; export K2_OUT; r=0
    ./build.sh "$opt" tests/selftest.c >/dev/null && ./build.sh "$opt" examples/hello/hello.c >/dev/null &&
        ./build.sh "$opt" tests/filetest.c >/dev/null &&
        ./build.sh "$opt" examples/mp3/mp3.c >/dev/null || return 1
    # About as many instructions per frame as a 6 MHz K2 runs.
    python3 tests/run_emu.py "$K2_OUT/mp3.pgz" --sd build/card/plain/card.img --steps 25001 \
        --frames 400 --quiet --sound build/card/plain/K2TEST.MP3 --expect FINISHED || r=1
    # tests/input.txt: some shifted typing, every key once, then held keys.
    ./build.sh "$opt" examples/input/input.c >/dev/null || return 1
    python3 tests/run_emu.py "$K2_OUT/input.pgz" --steps 25001 --frames 360 --quiet \
        --input "$(cat tests/input.txt)" --expect 'KEYS LEFT: 0' --expect 'KEY CODE: 134' \
        --expect "aA!\":Q2q3wa4zse5rd6cftx7yg8bhuv9ij0mkon-pl.;[,=]'/12 QWD" || r=1
    # tests/ps2.txt: the same idea as raw PS/2 bytes, with the awkward cases.
    python3 tests/run_emu.py "$K2_OUT/input.pgz" --steps 25001 --frames 420 --quiet \
        --input "$(cat tests/ps2.txt)" --expect 'KEYS LEFT: 0' --expect 'KEY CODE: 128' \
        --expect "aA!|~q1+90b\`q1zsaw2cxde43 vftr5nbhgy6mju78,kio09./l;p-'[=]\\" || r=1
    # The test song is 4 s long, so play 1 s at a time here.
    { echo '#define PLAY_FRAMES 60'; cat tests/mp3stop.c; } >"$K2_OUT/mp3stop.c"
    ./build.sh "$opt" "$K2_OUT/mp3stop.c" >/dev/null || return 1
    python3 tests/run_emu.py "$K2_OUT/mp3stop.pgz" --sd build/card/plain/card.img --steps 9001 \
        --frames 3000 --quiet --expect 'MP3STOP DONE' --reject BAD || r=1
    python3 tests/run_emu.py "$K2_OUT/selftest.pgz" --frames 4000 --quiet \
        --expect 'SELFTEST PASSED' --reject 'BAD ' || r=1
    for entry in '' --native-entry; do
        python3 tests/run_emu.py "$K2_OUT/hello.pgz" --frames 330 --quiet $entry \
            --expect 'HELLO, WILDBITS K2!' --expect '$D6A7: $11' \
            --expect 'This text went through flat RAM at $050000.' --expect '4 seconds' || r=1
    done
    for card in plain mbr; do
        files $card || r=1
    done
    files plain --bad-sector "$(cat build/card/plain/bad.txt)" || r=1
    python3 tests/run_emu.py "$K2_OUT/filetest.pgz" --frames 9000 --quiet \
        --expect 'init_sd failed: error 12' || r=1
    return $r
}

# files CARD [--bad-sector N]: every line filetest.c should print
files() {
    c=build/card/$1; shift
    set -- "$@" --expect 'missing.xyz: error 5' --expect 'Media: error 5' --expect 'too big: 0 7' \
        --expect 'not open: 0 8' --expect 'before init: 0 8' --expect 'FILETEST DONE' --reject BAD
    while read -r line; do
        case "$*:$line" in *--bad-sector*:k2coremgr*) line='k2coremgr.pgz: error 6' ;; esac
        set -- "$@" --expect "$line"
    done <$c/expect.txt
    python3 tests/run_emu.py "$K2_OUT/filetest.pgz" --sd $c/card.img --frames 9000 --quiet "$@"
}

mkdir -p build
python3 tests/mkcard.py build/card/plain
python3 tests/mkcard.py build/card/mbr --mbr
pids=
for opt in -O0 -O1 -O2 -O3; do
    one $opt >build/test$opt.log 2>&1 &
    pids="$pids $!"
done
fail=0
for p in $pids; do wait "$p" || fail=1; done
for opt in -O0 -O1 -O2 -O3; do sed "s/^/$opt /" build/test$opt.log; done

if ./build.sh -Os tests/selftest.c 2>/dev/null; then echo "-Os was accepted"; fail=1; fi
printf 'f:\n5251 : a2 fd __ LDX #$fd\n5253 : b5 30 __ LDA P3,x\n' >build/wrap.asm
if python3 tools/check816.py build/wrap.asm 2>/dev/null; then echo "check816 missed a wrap"; fail=1; fi

[ $fail -eq 0 ] && echo "all passed" || { echo "FAILED"; exit 1; }
