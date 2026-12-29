#!/bin/sh
set -eu
# Build and emulate the self test and hello at every supported optimization
# level, all in parallel. The file test runs on card images with and without a
# partition table, with a bad sector, and with no card. Needs mkfs.fat, mtools, Pillow,
# and the 65816 core in ../../smw/tools/emu (or
# K2_CPU_DIR). Also checks that -Os and wraparound code are refused.
cd "$(dirname "$0")/.."

# one GROUP -O?: each pair has its own output folder, so all can run at once.
one() {
    opt=$2; K2_OUT=$PWD/build/test$2-$1; export K2_OUT; r=0
    "$1" || r=1
    return $r
}

build() { ./build.sh "$opt" "$1" >/dev/null; }
emu() { f=$1; shift; python3 tests/run_emu.py "$K2_OUT/$f.pgz" --quiet "$@" || r=1; }

base() {
    build tests/selftest.c && build examples/hello/hello.c || return 1
    emu selftest --frames 4000 --expect 'SELFTEST PASSED' --reject 'BAD '
    for entry in '' --native-entry; do
        emu hello --frames 330 $entry --expect 'HELLO, WILDBITS K2!' --expect '$D6A7: $11' \
            --expect 'This text went through allocated SRAM.' --expect '4 seconds'
    done
    return $r
}

file() {
    build tests/filetest.c || return 1
    for card in plain mbr; do
        files $card || r=1
    done
    files plain --bad-sector "$(cat build/card/plain/bad.txt)" || r=1
    emu filetest --frames 9000 --expect 'init_sd failed: error 12'
    return $r
}

# The file test with the SD card module at $108000 (K2_FILE_FAR), and without it anywhere.
filefar() {
    mkdir -p "$K2_OUT"
    K2_OSCAR64=${OSCAR64:-} OSCAR64=$PWD/tests/oscar64far.sh ./build.sh "$opt" tests/filetest.c >/dev/null || return 1
    if python3 tests/run_emu.py "$K2_OUT/filetest.pgz" --sd build/card/plain/card.img --frames 1000 --quiet \
        --expect 'card ready' >/dev/null; then
        echo "filefar: it works without the module, so this tests nothing"; r=1
    fi
    python3 tests/addmodule.py "$K2_OUT/filetest.pgz" "$K2_OUT/k2file.bin" "$K2_OUT/far.pgz" || return 1
    mv "$K2_OUT/far.pgz" "$K2_OUT/filetest.pgz"
    files plain --expect 'block at 108000' || r=1
    files mbr || r=1
    return $r
}

# KIND CARD [run_emu.py options]: run writetest.c, then check the card it leaves
written() {
    kind=$1 c=build/card/$2 o=$K2_OUT/$1-$(basename "$2" .img); shift 2
    python3 tests/run_emu.py "$K2_OUT/write$kind.pgz" --quiet --sd $c --writes "$o.bin" --steps 25001 \
        --frames 9000 --expect 'WRITETEST DONE' --reject BAD "$@" &&
        python3 tests/checkcard.py $kind $c "$o.bin" "$o.img" || r=1
    rm -f "$o.img"
}

write() {
    mkdir -p "$K2_OUT"
    for kind in test full fails cut; do
        { echo "#define $(echo $kind | tr a-z A-Z)"; cat tests/writetest.c; } >"$K2_OUT/write$kind.c"
        build "$K2_OUT/write$kind.c" || return 1
    done
    written test plain/card.img
    written test mbr/card.img
    written full plain/full.img
    written cut plain/card.img
    written fails plain/card.img --bad-sector "$(python3 -c 'print(*open("build/card/plain/free.txt"))')"
    return $r
}

# The example: Return opens Media, the only folder; W writes a note, Backspace goes up.
# Keys: 1 Return, 9 W, 57 Backspace, 18 D, 63 STOP.
files_demo() {
    build examples/files/files.c || return 1
    emu files --steps 25001 --frames 400 --sd build/card/plain/card.img --writes "$K2_OUT/files.bin" \
        --input 90:key:1:1,93:key:1:0,150:key:9:1,153:key:9:0 --expect 'FOLDER  /Media' --expect 'SAVED: Written by k2lib'
    emu files --steps 25001 --frames 500 --sd build/card/plain/card.img --writes "$K2_OUT/files.bin" \
        --input 90:key:1:1,93:key:1:0,150:key:9:1,153:key:9:0,230:key:18:1,233:key:18:0,300:key:57:1,303:key:57:0 \
        --expect 'LOCKED.TXT' --reject 'FOLDER  /Media' --reject ERROR
    return $r
}

# About as many instructions per frame as a 6 MHz K2 runs.
mp3() {
    build examples/mp3/mp3.c || return 1
    emu mp3 --sd build/card/plain/card.img --steps 25001 --frames 400 \
        --sound build/card/plain/K2TEST.MP3 --expect FINISHED
    return $r
}

sprites() {
    build tests/spritetest.c && build examples/sprites/sprites.c || return 1
    emu spritetest --steps 25001 --frames 1200 --expect 'SPRITETEST PASSED' --reject BAD
    # Right through four coins, then STOP; the demo prints its score on the way out.
    emu sprites --steps 25001 --frames 400 --input 60:joy:3:1,130:joy:3:0,140:key:63:1 \
        --expect 'COINS: 4'
    return $r
}

# Each frame needs its real length here, for the beam: about 50,000 instructions.
line() {
    build tests/linetest.c && build tests/linemp3.c || return 1
    emu linetest --steps 50001 --frames 600 --expect 'LINETEST PASSED' --reject BAD
    emu linemp3 --sd build/card/plain/card.img --steps 25001 --frames 400 \
        --sound build/card/plain/K2TEST.MP3 --expect 'mp3 error 0' --expect 'LINEMP3 DONE' --reject BAD
    return $r
}

# Three still pictures, checked line by line, and one that must fail.
crowd() {
    mkdir -p "$K2_OUT"
    cp tests/addresses.h "$K2_OUT/"
    for p in 0 1 2 3; do
        places=8 pic=$p
        [ $p -lt 3 ] || { places=3 pic=2; }
        { printf '#define PICTURE %s\n#define PLACES %s\n' $pic $places; cat tests/crowdtest.c; } >"$K2_OUT/crowd$p.c"
        build "$K2_OUT/crowd$p.c" || return 1
    done
    for p in 0 1 2; do
        emu crowd$p --steps 50001 --frames 75 --beam 70 --expect 'LEFT OUT 0,'
    done
    if python3 tests/run_emu.py "$K2_OUT/crowd3.pgz" --quiet --steps 50001 --frames 75 --beam 70 >/dev/null; then
        echo "missing sprites were not noticed"; r=1
    fi
    build examples/crowd/crowd.c || return 1
    emu crowd --steps 50001 --frames 150 --input 120:key:63:1 --expect ' 0 BALLS LEFT OUT'
    return $r
}

tiles() {
    build tests/tiletest.c && build examples/tiles/tiles.c || return 1
    emu tiletest --steps 25001 --frames 1500 --expect 'ok   scroll' --expect 'TILETEST PASSED' --reject BAD
    # Hold down until the ground pushes back, then STOP.
    emu tiles --steps 25001 --frames 500 --input 60:joy:1:1,240:joy:1:0,300:key:63:1 \
        --expect 'GROUND: TOUCHED'
    return $r
}

# A song and a game at once: the music must stay exact and on time.
game() {
    build tests/psgtest.c && build examples/game/game.c || return 1
    emu psgtest --frames 700 --expect 'PSGTEST DONE' \
        --psg 440@30,660@30,880@30,1760@30,988@4,1319@6,1319@6,1319@6,1319@6,988@4
    emu game --steps 25001 --frames 500 --sd build/card/plain/card.img \
        --sound build/card/plain/K2TEST.MP3 --expect 'TIME UP' --expect 'MUSIC: YES' --expect 'WORST: 1'
    return $r
}

midi() {
    mkdir -p "$K2_OUT"
    { echo '#define SONG "TUNE.BLOB"'; cat examples/midi/midi.c; } >"$K2_OUT/midi.c"
    build "$K2_OUT/midi.c" || return 1
    emu midi --steps 25001 --frames 1700 --sd build/card/plain/card.img \
        --midi build/card/plain/TUNE.BLOB --expect 'PLAYING TUNE.BLOB' --expect 'DONE AFTER'
    return $r
}

# What is left in the registers after the last chord: 659 Hz, released.
# Keys: 3, 5, 6 are F7, F3, F5; 59 and 8 are 2 and 3; 54 TAB, 60 SPACE, 65 right, 12 Z.
music() {
    build examples/music/music.c || return 1
    c=build/card/plain
    emu music --steps 25001 --frames 300 --input 30:key:60:1,33:key:60:0 --expect 'ALL 3 TONE VOICES' \
        --psg 262@18,294@18,330@18,349@18,392@18,440@18,494@18,523@18
    # SID saw on the right only: Z held is C4, 262 Hz, on voice 3 and not on voice 0.
    emu music --steps 25001 --frames 120 --expect SAW --expect 'SPEAKER  RIGHT' --io 1500=fd --io 1501=11 --io 1504=21 --io 1401=00 \
        --input 30:key:5:1,33:key:5:0,40:key:65:1,43:key:65:0,50:key:54:1,53:key:54:0,60:key:54:1,63:key:54:0,80:key:12:1
    emu music --steps 25001 --frames 400 --sd $c/card.img --sound $c/SONG.WAV --rate 44100 \
        --input 30:key:3:1,33:key:3:0,40:key:59:1,43:key:59:0 --expect 'SONG FINISHED'
    emu music --steps 25001 --frames 1100 --sd $c/card.img --midi $c/TUNE.BLOB \
        --input 30:key:3:1,33:key:3:0,40:key:8:1,43:key:8:0 --expect 'SONG FINISHED'
    # The MP3 stays on time while the synth is played.
    emu music --steps 25001 --frames 500 --sd $c/card.img --expect 'NOT ON THE CARD: SONG.MP3' \
        --input 30:key:3:1,33:key:3:0,40:key:56:1,43:key:56:0
    return $r
}

sid() {
    build examples/sid/sid.c || return 1
    emu sid --frames 900 --expect 'SID DONE' --io 16a1=48 --io 140e=3f --io 140f=2d --io 1412=40 \
        --io 1504=20 --io 1418=0f --io 1518=0f
    return $r
}

# 440 Hz is $244 in block 4, so $A0 gets 44 and $B0 gets key on ($20) + 4 * block + 2.
# No voice uses $046 or $146, so they show that init_opl cleared both halves.
opl() {
    build tests/opltest.c && build examples/opl/opl.c || return 1
    c=build/card/plain
    emu opltest --steps 25001 --frames 900 --sd $c/card.img --vgm $c/TEST.VGM --expect 'OPLTEST DONE' --reject BAD \
        --opl 0a0=44 --opl 0b0=32 --opl 0a4=b3 --opl 0b4=2e --opl 1a0=93 --opl 1b0=36 --opl 1a1=44 --opl 1b1=12 \
        --opl 0a1=ff --opl 0b1=3f --opl 105=01 --opl 046=3f --opl 146=3f
    emu opl --steps 25001 --frames 2200 --sd $c/card.img --vgm $c/SONG.VGM --expect 'SONG FINISHED' --expect 'OPL DONE'
    return $r
}

# Keys 56, 59 and 8 are 1, 2 and 3. The song is long, so its frames are shorter.
vgm() {
    build examples/vgm/vgm.c || return 1
    c=build/card/plain
    emu vgm --steps 9001 --frames 6500 --sd $c/card.img --vgm $c/PRELUDE.VGM --input 60:key:56:1,63:key:56:0 \
        --expect FINISHED --voices 0-17
    emu vgm --steps 25001 --frames 700 --sd $c/card.img --input 60:key:59:1,63:key:59:0 --reject LOADING --voices 0-8
    emu vgm --steps 25001 --frames 700 --sd $c/card.img --input 60:key:8:1,63:key:8:0 --reject LOADING --voices 9-17
    return $r
}

# The test song is 4 s long, so play 1 s at a time here.
mp3stop() {
    mkdir -p "$K2_OUT"
    { echo '#define PLAY_FRAMES 60'; cat tests/mp3stop.c; } >"$K2_OUT/mp3stop.c"
    build "$K2_OUT/mp3stop.c" || return 1
    emu mp3stop --sd build/card/plain/card.img --steps 9001 --frames 3000 \
        --expect 'MP3STOP DONE' --reject BAD
    return $r
}

input() {
    build examples/input/input.c || return 1
    # tests/input.txt: some shifted typing, every key once, then held keys.
    emu input --steps 25001 --frames 360 \
        --input "$(cat tests/input.txt)" --expect 'KEYS LEFT: 0' --expect 'KEY CODE: 134' \
        --expect "aA!\":Q2q3wa4zse5rd6cftx7yg8bhuv9ij0mkon-pl.;[,=]'/12 QWD"
    # tests/ps2.txt: the same idea as raw PS/2 bytes, with the awkward cases.
    emu input --steps 25001 --frames 420 \
        --input "$(cat tests/ps2.txt)" --expect 'KEYS LEFT: 0' --expect 'KEY CODE: 128' \
        --expect "aA!|~q1+90b\`q1zsaw2cxde43 vftr5nbhgy6mju78,kio09./l;p-'[=]\\"
    return $r
}

# Bytes from a mouse: three for each report. To 200, 100, a left click, then the middle
# button held. On channel 1, as on a Y cable, with a keyboard on 0.
mouse() {
    build tests/mousetest.c && build examples/piano/piano.c || return 1
    m=40:mouse:8:1,40:mouse:100:1,40:mouse:0:1,42:mouse:8:1,42:mouse:0:1,42:mouse:40:1
    m=$m,44:mouse:24:1,44:mouse:236:1,44:mouse:0:1,50:mouse:9:1,50:mouse:0:1,50:mouse:0:1
    m=$m,50:mouse:8:1,50:mouse:0:1,50:mouse:0:1,60:mouse:12:1,60:mouse:0:1,60:mouse:0:1
    set -- --steps 25001 --frames 90 --expect 'MOUSE: YES  X 200  Y 100' --expect 'HELD: 0 0 1  CLICKS: 1 0 1'
    emu mousetest "$@" --mouse 0 --input $m
    emu mousetest "$@" --mouse 1 --input $m,70:ps2:28:1,72:ps2:240:1,72:ps2:28:1 --expect '  a'
    # Bytes at any moment, as from a real mouse: none may be lost.
    build tests/mousejump.c || return 1
    python3 tests/mousestream.py "$K2_OUT/stream.bin"
    emu mousejump --steps 25001 --frames 1100 --mouse 0 --mouse-stream "60:$K2_OUT/stream.bin" \
        --expect 'JUMPS 0  LET GO 0  AT 200 100'
    # Plugged in late: it reports itself.
    emu mousetest "$@" --mouse 1 --input 30:mouse:170:1,30:mouse:0:0,$m
    # Middle C at 32, 120, across to C sharp at 40, let go.
    emu piano --steps 25001 --frames 300 --mouse 0 --psg 262@10,277@10 \
        --input 200:mouse:24:1,200:mouse:128:1,200:mouse:0:1,200:mouse:24:1,200:mouse:128:1,200:mouse:0:1,200:mouse:9:1,200:mouse:0:1,200:mouse:0:1,210:mouse:9:1,210:mouse:16:1,210:mouse:0:1,220:mouse:8:1,220:mouse:0:1,220:mouse:0:1,240:key:63:1
    return $r
}

gfx() {
    build tests/loadtest.c && build examples/beach/beach.c || return 1
    images=build/card/plain/images.img
    emu loadtest --sd "$images" --frames 7000 --expect "LOADTEST PASSED" --reject BAD
    emu loadtest --sd "$images" --frames 1000 --bad-sector "$(cat build/card/plain/image-sector.txt)" --expect "Read error handled" --reject BAD
    emu beach --sd "$images" --frames 3000 --expect "Both pictures displayed"
    build examples/snapshot/snapshot.c || return 1
    emu snapshot --steps 25001 --frames 400 --input 300:key:63:1 --expect "Background restored"
    build tests/sramtest.c || return 1
    emu sramtest --steps 25001 --frames 400 --expect "SRAMTEST PASSED" --reject BAD
    build tests/gfxtest.c && build examples/picture/picture.c || return 1
    emu gfxtest --steps 25001 --frames 4000 --expect 'GFXTEST PASSED' --reject BAD
    emu picture --steps 25001 --frames 240 --sd build/card/plain/card.img \
        --input 150:key:59:1 --picture build/card/plain/TESTCARD.K2P
    return $r
}

# A made-up WizFi360. The network's name and password need escaping in AT commands.
wifi() {
    build tests/wifitest.c && build examples/printer/printer.c || return 1
    emu wifitest --steps 9001 --frames 5000 --wifi "$K2_OUT/wifi.bin" --expect 'WIFITEST PASSED' --reject BAD
    emu wifitest --steps 9001 --frames 2500 --expect 'NO MODULE: ERROR 5'
    python3 -c "import sys; sys.exit(open('$K2_OUT/wifi.bin', 'rb').read() != bytes(i * 7 & 255 for i in range(5000)))" ||
        { echo "wifitest: other bytes arrived"; r=1; }
    # P prints, then any key, and L leaves the network.
    emu printer --steps 9001 --frames 2700 --wifi "$K2_OUT/page.bin" \
        --input 500:key:41:1,503:key:41:0,2500:key:41:1,2503:key:41:0,2580:key:42:1,2583:key:42:0 --expect 'DONE'
    python3 tests/checkpage.py "$K2_OUT/page.bin" "$K2_OUT/page.png" || r=1
    return $r
}

# Made-up printers that know IPP, one PART of the test at a time.
ipp() {
    pids=
    mkdir -p "$K2_OUT"
    for part in 1 2 3; do
        { echo "#define PART $part"; cat tests/ipptest.c; } >"$K2_OUT/ipp$part.c"
        build "$K2_OUT/ipp$part.c" || return 1
    done
    build examples/ipp/ipp.c && build tests/findtest.c && build examples/find/find.c || return 1
    emu findtest --steps 9001 --frames 2500 --wifi "$K2_OUT/find.bin" --expect 'FOUND 3 IN' --expect 'Inky Colour 5100 [A1], 192.168.1.101, COLOUR' \
        --expect 'Grey Laser, 192.168.1.102, GREY' --expect 'Caf?, 192.168.1.110:8631, GREY' \
        --expect 'ONLY 1: Inky' --expect 'OPEN: 0' --expect 'FINDTEST DONE'
    emu find --steps 9001 --frames 2600 --wifi "$K2_OUT/findpage.bin" \
        --input 1100:key:56:1,1103:key:56:0 --expect 'Caf?' --expect 'PRINTING ON Inky Colour 5100' --expect 'DONE: THE PRINTER HAS' --reject FAILED
    python3 tests/checkipp.py "$K2_OUT/findpage.bin" "$K2_OUT/findpage" 4 || r=1
    for part in 1 2 3; do
        ( emu ipp$part --steps 6001 --frames 5000 --wifi "$K2_OUT/ipp$part.bin" --expect 'IPPTEST PASSED' --reject BAD
          python3 tests/checkipp.py "$K2_OUT/ipp$part.bin" "$K2_OUT/page$part" $part || r=1
          exit $r ) &
        pids="$pids $!"
    done
    for p in $pids; do wait $p || r=1; done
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
groups='base file filefar write files_demo mp3 mp3stop input mouse gfx sprites line crowd tiles game midi sid opl vgm music wifi ipp'
pids=
for opt in -O0 -O1 -O2 -O3; do
    for g in $groups; do
        one $g $opt >build/test$opt-$g.log 2>&1 &
        pids="$pids $!"
    done
done
fail=0
for p in $pids; do wait "$p" || fail=1; done
for opt in -O0 -O1 -O2 -O3; do
    for g in $groups; do sed "s/^/$opt $g: /" build/test$opt-$g.log; done
done

# The ready-made drivers must match the source, and be enough without 64tass.
for b in k2drv k2file k2mp3; do
    cmp build/test-O2-base/$b.bin prebuilt/$b.bin || { echo "prebuilt/$b.bin is stale: ./build.sh --prebuilt"; fail=1; }
done
K2_TASS=none K2_OUT=$PWD/build/notass ./build.sh examples/hello/hello.c >/dev/null &&
    cmp build/notass/hello.pgz build/test-O2-base/hello.pgz && echo "PASS without 64tass" || fail=1

if ./build.sh -Os tests/selftest.c 2>/dev/null; then echo "-Os was accepted"; fail=1; fi
printf 'f:\n5251 : a2 fd __ LDX #$fd\n5253 : b5 30 __ LDA P3,x\n' >build/wrap.asm
if python3 tools/check816.py build/wrap.asm 2>/dev/null; then echo "check816 missed a wrap"; fail=1; fi

[ $fail -eq 0 ] && echo "all passed" || { echo "FAILED"; exit 1; }
