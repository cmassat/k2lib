# Quick start

Write a C program for the F256K2 with the ready-made drivers. You need no
assembler and no 65816 knowledge.

You need a K2 with an SD card (FAT32), Python 3, and
[oscar64](https://github.com/drmortalwombat/oscar64), the C compiler.

## 1. See it run

Download a demo such as `sprites.pgz` from the
[releases page](https://github.com/cmassat/k2lib/releases), copy it to the main
folder of the SD card, and start it from the K2.

## 2. Get the tools

On Linux, with git, make and a C++ compiler installed:

```sh
git clone https://github.com/drmortalwombat/oscar64
make -C oscar64/make compiler
git clone https://github.com/cmassat/k2lib
```

## 3. Write a program

Save this as `mygame/main.c`, beside the `k2lib` folder:

```c
#include <k2.h>

int main(void)
{
    init_text();
    init_input();
    printf("Hello from my game!\n");

    while (!key_down(K2_KEY_STOP))      // Esc on a PS/2 keyboard
    {
        wait_frame();                   // 60 times a second
        input_update();
    }
    k2_reset();                         // back to BASIC
    return 0;
}
```

## 4. Build it

```sh
K2_OUT=$PWD/mygame/build k2lib/build.sh mygame/main.c
```

Copy `mygame/build/main.pgz` to the SD card and start it.

## The ready-made files

| File in `prebuilt/` | What it is | In your program |
| --- | --- | --- |
| `k2drv.bin` | startup, native mode, flat memory, interrupts, text | always |
| `k2file.bin` | SD card: reading and writing files, folders | if it calls `init_sd()` |
| `k2mp3.bin` | MP3 playback | if it calls `init_mp3()` |

You never load these yourself: the compiler puts them inside your `.pgz`. They
belong to the C files they came with, so do not mix them with another version of
k2lib.

## Without build.sh

For your own makefile, or a system without a Unix shell, these are the two steps.
The `build` folder must exist.

```sh
oscar64/bin/oscar64 -n -O2 -tm=x16 -tf=bin -i=k2lib/include -i=k2lib/src -i=k2lib/prebuilt -o=build/main.bin mygame/main.c
python3 k2lib/tools/mkpgz.py build/main.bin k2lib/prebuilt/k2drv.bin build/main.pgz
```

Use `-O0` to `-O3`, never `-Os`: its code goes wrong on a 65816 in native mode.
`build.sh` also checks for that kind of code; to do the same, run
`python3 k2lib/tools/check816.py build/main.asm`.

## Next

- [Save and restore a bitmap](README.md#save-and-restore-a-background) without choosing an SRAM address.

- [README.md](README.md) lists what to start and what to call every frame for
  graphics, sound, files and input.
- `examples/` has a small program for each feature, and `examples/game` uses nearly
  all of them.
- `include/k2.h` lists every call.
