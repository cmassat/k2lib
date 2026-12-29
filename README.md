# k2lib

C for the Wildbits / Foenix **F256K2 (Core2x, 65816)** with an unmodified
[oscar64](https://github.com/drmortalwombat/oscar64). The compiler produces
ordinary 8-bit code. A small 65816 driver, assembled by 64tass and embedded in
the program, does what C cannot: native mode, 24-bit memory, interrupts, text.

## Try it

Ready-to-run demos are on the [releases page](https://github.com/cmassat/k2lib/releases):
copy them to the SD card's main folder and start them from the K2. Reports of what
works and what does not are welcome as
[issues](https://github.com/cmassat/k2lib/issues).

To write your own program without an assembler, follow [QUICKSTART.md](QUICKSTART.md).

## How it works

oscar64 compiles all the C, yours and k2lib's. It only knows the 6502, whose code
a 65816 also runs, so the parts that need a 65816 are written by hand in assembly
and called from C like any other function. `build.sh` runs the three steps:

1. **64tass** assembles the 65816 code in `src/`. Without 64tass, the same code comes
   ready-made from `prebuilt/`.
2. **oscar64** compiles your program with the library, and embeds that code.
3. **Python scripts** check the result and pack it as a `.pgz` for the K2.

So your own C does not get 16-bit 65816 instructions; that would take a change to
the compiler. What it gets is access to the whole machine.

| Where | What |
| --- | --- |
| `include/k2.h` | every call, for your programs |
| `src/k2.c` | the core: memory, I/O, text, time |
| `src/k2_sram.c` | SRAM allocation and bitmap snapshots |
| `src/k2drv.asm` | 65816: startup, native mode, flat memory, interrupts, text |
| `src/audio/` | `k2_psg.c`, `k2_sid.c`, `k2_midi.c` (SAM2695), `k2_opl.c` (OPL3), `k2_mp3.c` and its 65816 driver |
| `src/gfx/` | `k2_gfx.c` (bitmap), `k2_image.c` (image loader), `k2_sprite.c`, `k2_crowd.c` (multiplexer), `k2_line.c` (line interrupt), `k2_tile.c` |
| `src/input/` | `k2_input.c`: keyboards, mouse and joysticks; `k2_mouse.c`: the mouse calls |
| `src/net/` | `k2_wifi.c`: Wi-Fi and TCP with a WizFi360 module. `k2_ipp.c`: printing |
| `src/fat/` | `k2_file.c` (reading), `k2_write.c` (folders, writing) and the 65816 SD card and FAT32 drivers |
| `src/k2file.asm` | 65816: joins the SD card and MP3 drivers to the C code |

## Use it in your own program

k2lib stays in its own folder. Your program has one `#include`, and one script
builds it.

**1. Set up once.** Install Python 3, put oscar64 beside k2lib, and build it:

```sh
git clone https://github.com/drmortalwombat/oscar64
make -C oscar64/make compiler
git clone https://github.com/cmassat/k2lib
```

You need [64tass](https://tass64.sourceforge.net/) only to change the assembly code.
If oscar64 is somewhere else, set `OSCAR64=/path/to/oscar64/bin/oscar64`.

**2. Write a program**, `mygame/main.c`:

```c
#include <k2.h>

int main(void)
{
    init_text();
    init_input();
    printf("Hello from my game!\n");

    while (!key_down(K2_KEY_STOP))
    {
        wait_frame();           // 60 times a second
        input_update();
        // your game goes here
    }
    k2_reset();                 // back to BASIC
    return 0;
}
```

**3. Build it:**

```sh
K2_OUT=$PWD/mygame/build k2lib/build.sh mygame/main.c      # -O0 to -O3 before the name
```

**4. Run it.** Copy `mygame/build/main.pgz` to the SD card and start it from the
K2. Or load it over the USB debug port, with
[FoenixMgr](https://github.com/pweingar/FoenixMgr) beside k2lib:

```sh
k2lib/deploy.sh mygame/build/main.pgz /dev/ttyUSB2
k2lib/deploy.sh --flash /dev/ttyUSB2        # afterwards, then power-cycle: BASIC again
```

Then add what the program needs:

| To get | Start with | Every frame |
| --- | --- | --- |
| Graphics, sprites, tile maps | `init_bitmap()` | move or scroll things |
| More than 128 sprites | `init_bitmap()`, `crowd_use()` | `crowd_add()`, `crowd_show()` |
| Files and folders on the SD card | `init_sd()` | |
| MP3 music | `init_sd()`, `init_mp3()`, `stream_mp3()` | `mp3_update()` |
| PSG sound effects | `init_psg()`, `psg_play()` | `psg_update()` |
| SID | `init_sid()`, `sid_voice()`, `sid_note()` | |
| Synth notes and songs | `init_midi()`, `midi_play()` | `midi_update()` |
| OPL3 notes and VGM songs | `init_opl()`, `opl_note()`, `vgm_play()` | `vgm_update()` |
| Keyboard, mouse and joysticks | `init_input()`, `mouse_show()` | `input_update()` |
| Wi-Fi | `init_wifi()`, `wifi_join()` | |
| Sending, printing on a network printer | `init_wifi()`, `tcp_open()`, `tcp_send()` | |

- **More source files:** oscar64 does not link object files. A header names its own
  source file with `#pragma compile("enemy.c")`, and including it is enough.
- **Size:** code, variables, heap and C stack share 32 KB, `$4000-$BFFF`.
  Pictures, songs and maps go in flat RAM, see Memory below.
- **Start from an example:** `examples/hello` is the smallest, `examples/game`
  uses nearly everything. `./build.sh examples/game/game.c && ./deploy.sh game`

`include/k2.h` lists every call. Each `init_` call runs the earlier ones if needed.

## Files

```c
char buf[256];
if (!init_sd())
    printf("card error %02x\n", file_error());
far_t picture = sram_alloc(0x40000ul);
if (picture && load_file("picture.bin", picture, 0x40000ul))   // whole file to flat RAM
    printf("%lu bytes\n", file_size());
sram_free(picture);
if (open_file("notes.txt")) {                      // or piece by piece
    unsigned n;
    while ((n = read_file(buf, sizeof(buf))) > 0)
        use(buf, n);
    close_file();
}
```

FAT32, one file open at a time, names up to 52 characters. `init_sd` copies a 7 KB
module to `$C000`; only programs that call it carry that code. In `src/fat/`,
`chip.asm`, `sdcard.asm` and `fat32.asm` are unmodified copies of the Core2Test-mmu drivers.
They are built with `sd.SD_WAIT=1`, for the released core. The drivers' own
default is for the unreleased 25 MHz core and fails here with error `19`.

### Folders

```c
struct K2DirEntry e;
far_t entries = sram_alloc(65536ul);
if (entries && change_dir("MUSIC")) {                         // also "..", "/" and "/MUSIC/LOUD"
    unsigned n = load_dir(entries, 65536ul);      // 64 bytes for each entry
    for (unsigned i = 0; i < n; i++) {
        far_read(&e, entries + i * 64ul, 64);
        printf("%s %lu\n", e.name, e.size);        // e.attr & K2_DIR_FOLDER: a folder
    }
}
sram_free(entries);
```

Every other call uses the current folder, and takes a plain name without a path.

### Writing

```c
far_t data = sram_alloc(sizeof(scores));
if (data) {
    far_write(data, scores, sizeof(scores));
    save_file("SCORES.DAT", data, sizeof(scores));
    sram_free(data);
}

if (create_file("log.txt")) {                      // or piece by piece
    write_file("hello\n", 6);
    if (!finish_file())                            // nothing is saved until this
        printf("error %d\n", file_error());
}
delete_file("old.txt");
```

- **Safe replacing:** the old file stays whole until `finish_file` or `save_file` has
  written all of the new one. So the card needs room for both. If the power goes
  while writing, some space can stay in use; a disk check on a PC frees it.
- **One at a time:** until `finish_file`, other file calls fail with `K2_FILE_BUSY`.
- **Music:** folder and writing calls end MP3 and WAV playback, which reads the card too.
- **Not there:** appending, making or deleting folders, renaming. Files are dated
  2026-01-01, because the K2's clock is not read.

`examples/files` browses the card. On a K2 it went in and out of folders, and saved and
deleted a note. The rest is tested on card images, with `fsck.fat` and with the power
cut after every write.
**Back up a card before you try your own writing code.**

## MP3 and WAV

```c
if (init_sd() && init_mp3() && stream_mp3("song.mp3"))
    while (mp3_update()) {      // false at the end of the file
        // your frame's work
        wait_frame();
    }
```

`mp3_update` feeds the VS1053b what the elapsed frames need, so call it at least
every 4 frames. The rate comes from the file's header; 128 kbps is assumed if
none is found. `stop_mp3` ends playback early, and so does opening another file.
CD-quality WAV (44.1 kHz, 16-bit, stereo) is too much for the released 6 MHz
core: it plays about 9% slow and leaves no time for the program. Use 22.05 kHz
stereo or less, or an MP3.
`init_mp3` copies a 3 KB module to `$0200`. See `examples/mp3`.
Copy `examples/mp3/K2TEST.MP3` to the SD card's main folder for `examples/mp3`,
`examples/game` and `tests/mp3stop.c`. `mksong.py` beside it made the song, which
is original and under k2lib's license.
`src/audio/vs1053b.asm` is an unmodified copy from Core2Test.

## Keyboard and joystick

```c
init_input();
for (;;) {
    input_update();                 // once per frame
    char c = key_get();             // typed: ASCII or K2_CH_..., 0 if none
    if (key_down(K2_KEY_W) || (joy_state(0) & K2_JOY_UP))   // held
        move_up();
    wait_frame();
}
```

The built-in keyboard (core 02020112 or newer) and a PS/2 keyboard both work, at
the same time. PS/2 means scan code set 2 and a US layout; its number pad types
characters only, as if Num Lock is on, and its lock lights stay off. Plug it in
before turning the K2 on. `examples/input` lights up each key as it is pressed.

## Mouse

```c
init_input();
mouse_show(true);                       // the pointer, an arrow
for (;;) {
    wait_frame();
    input_update();                     // also moves the pointer
    if (mouse_clicked(K2_MOUSE_LEFT) && mouse_x() >= 100 && mouse_x() < 160
            && mouse_y() >= 50 && mouse_y() < 70)
        play();                         // a button of 60 x 20 at 100, 50
}
```

A PS/2 mouse, plugged in directly or on a Y cable next to a PS/2 keyboard. k2lib finds
out by itself which is which; `mouse_found()` says whether there is one, from about 12
frames after `init_input()`.

- `mouse_x()` and `mouse_y()` are in bitmap coordinates, 0-319 and 0-239. In text mode,
  the pointer is on column `mouse_x() / 4`, row `mouse_y() / 4`.
- `mouse_clicked` is true once for each press, so use it for buttons. `mouse_down` is
  true for as long as it is held, so use it for sliders and dragging.
- The pointer works over text and bitmap, in front of everything, and takes no sprite.
  For your own shape, write 16 x 16 greys to `$F00C00` after `mouse_show`: 0 is
  see-through, 255 white. Its top left pixel is what points.

`examples/piano` has keys to click and slide along, and a volume slider: a start
for music programs.

## Bitmap graphics

```c
init_bitmap();                                  // 320 x 240, 256 colours
bitmap_box(40, 40, 100, 60, K2_RED);
bitmap_line(0, 0, 319, 239, K2_RGB(5, 3, 0));   // each part 0-5
if (init_sd() && load_picture("PHOTO.K2P"))     // replaces the colours too
    for (int i = 0; i < 120; i++) wait_frame();
show_text();                                    // the text is still there
```

`python3 tools/mkpic.py photo.jpg PHOTO.K2P` converts an image (needs Pillow).
Loading one takes about a third of a second. Text and bitmap are separate
screens; `show_text` and `show_bitmap` switch between them. Large boxes and
`bitmap_clear` use the DMA engine, which waits for vertical blank: up to a frame.
Only fills use it, because Core2Test's `dma_probe` found that long copies go
wrong. Colour 0 is transparent in hardware, so `set_palette(0, ...)` also sets
the background. See `examples/picture`.

### Load images into SRAM

Call `init_sd()` once. Each successful `bitmap_load()` returns `true` and
stores a handle to a separate bitmap in SRAM until you call `bitmap_free()`.
See [the two-image example](examples/beach/beach.c), or
[examples/twopics/twopics.c](examples/twopics/twopics.c) for loading two raw
images from a single file with `bitmap_alloc()`.

```c
if (!init_sd()) return 1;
Bitmap beach = 0, forest = 0;
if (bitmap_load(&beach, "beach.raw") && bitmap_load(&forest, "forest"))
{
    char color = bitmap_get_pixel(beach, 100, 50);
    bitmap_set_pixel(forest, 10, 20, color);
    init_bitmap();
    bitmap_display(beach);
    for (int i = 0; i < 120; i++) wait_frame();
    bitmap_display(forest);
}
bitmap_free(beach);
bitmap_free(forest);
```

On failure, `bitmap_load()` returns `false` and sets the handle to zero.
Free a previous image before reusing a variable.

`bitmap_load()` ignores the extension and copies every byte directly into SRAM.
Use headerless, row-major pixel data, one palette index per byte, starting
at the top left. The loader accepts 64,000 bytes (320 × 200) or 76,800 bytes
(320 × 240). Check `file_error()` immediately on failure for the reason. A load
closes any previous open file.

Coordinates start at (0, 0) in each image. An out-of-range read returns zero
and an out-of-range write returns false. `bitmap_display()` copies the image
to the active bitmap, using the current palette. Short images get 20 rows of
color zero above and below. Freeing the source leaves the displayed copy intact.
For a .K2P file with an embedded palette, use `load_picture()` instead.

### Save and restore a background

Build the checkerboard demo with `./build.sh examples/snapshot/snapshot.c`.
Press STOP after the red box disappears.

Use `bitmap_alloc()` for a full screen without choosing an address or calculating
its size. This example shows a red box for two seconds.

```c
init_bitmap();
bitmap_clear(K2_NAVY);
far_t background = bitmap_alloc();
if (background)
{
    bitmap_save(background);
    bitmap_box(40, 40, 100, 60, K2_RED);
    for (int i = 0; i < 120; i++) wait_frame();
    bitmap_restore(background);
    bitmap_free(background);
}
```

Each buffer holds 76,800 pixel indices. Save before restoring. The palette,
sprites and tile maps stay as they are. Both copy calls return `false` without
copying if the address does not start a live allocation of at least
`K2_BITMAP_BYTES` bytes. Freeing a buffer makes its address available for reuse.
Discard your copy of the address when you free it.

### Allocate other SRAM buffers

```c
far_t data = sram_alloc(90000ul);
if (data)
{
    far_poke(data + 89999ul, 42);
    sram_free(data);
}
```

`sram_alloc` enables flat memory and returns a `far_t` for use with the
`far_*` and file calls. The bytes are uninitialized. Both allocators share
992 KiB above the text planes, enough for 13 screen buffers. They return zero
for a zero size, insufficient contiguous space, or 32 live allocations.
Use `ul` on large sizes because Oscar64 has 16-bit integers.

Use `gfx_alloc(bytes)` for sprites, tile sets and maps. It uses a separate
693 KiB of video-accessible SRAM, rounding each allocation up to 64 bytes.
All three allocators share the 32-block limit. Release graphics blocks with
`sram_free` after the hardware has stopped using them. Allocate once when
setting up a scene and reuse those buffers across frames.

v0.6 replaces `K2_SPRITES`, `K2_TILES` and `K2_MAPS` with
`gfx_alloc`, and `K2_MUSIC` with `sram_alloc`. The display buffer remains
at `K2_BITMAP`. Avoid manual writes into either pool outside your own blocks.


## Sprites

```c
far_t pixels = gfx_alloc(16 * 16);
if (!pixels) return 1;
far_write(pixels, art, 256);        // 16 x 16 pixels, colour 0 see-through
sprite_image(0, pixels, 16);        // sprite 0 uses it
sprite_move(0, 100, 60);
sprite_show(0);
if (sprites_touch(0, 1))
    pick_up();
```

128 sprites, 0 to 127, of 8, 16, 24 or 32 pixels, in bitmap coordinates and colours.
Lower numbers are in front. Several sprites can share one image. Move them right after
`wait_frame()`. `examples/sprites` is a ship to steer around.

| You want | Use |
| --- | --- |
| a few sprites | `sprite_move()` and the others, right after `wait_frame()` |
| one drawing that faces both ways | `sprite_flip()` |
| dozens, up to all 128 | `sprites_batch(true)`, then `sprites_flush()` every frame |
| more than 128, up to 192 | a crowd: `crowd_add()`, `crowd_show()` |

Flipping and sprites 64 to 127 need a current K2 core. The three programs below are
complete: save one as `main.c` and build it as shown above.

### Flipping

`sprite_flip(n, across, down)` mirrors a sprite left to right, top to bottom, or both. It
stays that way until the next `sprite_flip`, whatever else changes. So a fish drawn once,
facing right, can swim both ways:

```c
#include <k2.h>

static const char fish[] =
    "                "
    "                "
    "       ###      "
    "      ####      "
    "#    #######    "
    "##  #########   "
    "### ########o#  "
    "############### "
    "############### "
    "### ########### "
    "##  #########   "
    "#    #######    "
    "      ####      "
    "       ##       "
    "                "
    "                ";

int main(void)
{
    init_bitmap();
    far_t pixels = gfx_alloc(16 * 16);
    if (!pixels) return 1;
    for (int i = 0; i < 256; i++)
        far_poke(pixels + i, fish[i] == '#' ? K2_ORANGE : fish[i] == 'o' ? K2_BLUE : 0);
    sprite_image(0, pixels, 16);
    sprite_show(0);

    int x = 0, step = 1;
    for (;;)
    {
        wait_frame();
        x += step;
        if (x == 0 || x == 304)
        {
            step = -step;
            sprite_flip(0, step < 0, false);    // look where it is going
        }
        sprite_move(0, x, 100);
    }
}
```

### All 128 sprites

There is too little time after `wait_frame()` to move dozens of sprites one by one before
the picture starts. With `sprites_batch(true)` the sprite calls only take notes, at any
time in the frame, and `sprites_flush()` shows them all together. Snow, with every sprite:

```c
#include <k2.h>

static int x[128], y[128];

int main(void)
{
    init_bitmap();
    far_t pixels = gfx_alloc(8 * 8);
    if (!pixels) return 1;
    far_fill(pixels, 0, 64);                // an 8 x 8 image, see-through,
    for (char i = 2; i < 5; i++)
        far_fill(pixels + 8 * i + 2, K2_WHITE, 3);      // with a 3 x 3 flake

    sprites_batch(true);                        // once
    for (char i = 0; i < 128; i++)
    {
        x[i] = rand() % 320;
        y[i] = rand() % 240;
        sprite_image(i, pixels, 8);         // all share the image
        sprite_show(i);
    }
    for (;;)
    {
        for (char i = 0; i < 128; i++)
        {
            y[i] += 1 + (i & 1);                // half of them fall faster
            if (y[i] >= 240)
                y[i] = -8;
            sprite_move(i, x[i], y[i]);
        }
        wait_frame();
        sprites_flush();                        // every frame, right after it
    }
}
```

### More than 128: multiplexing

A crowd is up to 192 sprites that share a few hardware ones. Add them all every frame, in
any order. k2lib sorts them by height, and uses each hardware sprite again further down
the screen, from the line interrupt. Here 160 squares share 63 hardware sprites, and
sprite 0 stays an ordinary one:

```c
#include <k2.h>

#define MANY 160

static int x[MANY], y[MANY];

int main(void)
{
    init_input();
    init_bitmap();
    far_t pixels = gfx_alloc(512);
    if (!pixels) return 1;
    far_fill(pixels, K2_CYAN, 64);          // 8 x 8, for the crowd
    far_fill(pixels + 256, K2_YELLOW, 256); // 16 x 16, for the player
    for (char i = 0; i < MANY; i++)
    {
        x[i] = rand() % 312;
        y[i] = rand() % 232;
    }

    int px = 152, py = 112;
    sprite_image(0, pixels + 256, 16);      // the player: not in the crowd,
    sprite_show(0);                             // so always in front of it
    crowd_use(1, 63);                           // the crowd gets sprites 1 to 63

    while (!key_down(K2_KEY_STOP))
    {
        for (char i = 0; i < MANY; i++)
        {
            if (++x[i] == 320)
                x[i] = -8;
            crowd_add(x[i], y[i], pixels, 8, 0);
        }
        crowd_show(0);                          // from the next frame on
        wait_frame();

        input_update();
        px += key_down(K2_KEY_RIGHT) - key_down(K2_KEY_LEFT);
        py += key_down(K2_KEY_DOWN) - key_down(K2_KEY_UP);
        sprite_move(0, px, py);
    }
    k2_reset();
    return 0;
}
```

- **Flipping:** the last argument of `crowd_add` is 0, `K2_FLIP_ACROSS`, `K2_FLIP_DOWN`,
  or both added together.
- **Too many at one height:** a hardware sprite is free again only below the last thing it
  drew, so with 63 of them no more than 63 fit side by side. `crowd_show` returns how
  many it had to leave out.
- **In front:** which of two overlapping crowd sprites is in front can change as they
  move. Keep those where it matters out of the crowd, as above.
- **Time:** about a quarter of the frame for 64 sprites, just under half for 128.
- **With a gradient:** a crowd uses `lines_show()` itself. Give your own list to
  `crowd_show(list)` instead, and both work together.

`examples/crowd` has 128 balls, shaded and bouncing, under a sky with a gradient.

## Changing things partway down the screen

VICKY reads the sprites, the background colour and the `tile_set` addresses while it
draws, so a list of writes can change them at chosen lines, from the line interrupt:

```c
static K2Line list[3];                  // one more than there are writes
static char blue[3] = {200, 80, 0}, green[3] = {0, 90, 0};     // B, G, R

line_write(list, 0, 0xF0100D, blue, 3);         // the background: sky,
line_write(list + 1, 160, 0xF0100D, green, 3);  // and grass from line 160
line_end(list + 2);
lines_show(list);                       // every frame, until lines_show(0)
```

The list and its data are read when each line comes, so keep them `static`. To change
them, fill a second list, call `lines_show` with it and then `wait_frame()`; after that
the first is free. One write of eight sprites' registers takes about a line or two, and
sprites can be used again a line after that: `tests/linetest.c` shows 48 with 8. Tile
map positions cannot change this way, because VICKY reads them once per frame.

## Tile maps

```c
far_t tiles = gfx_alloc(256 * 64);
far_t cells = gfx_alloc(2ul * 104 * 30 + 2);
if (!tiles || !cells) return 1;
// Fill tiles with your artwork before displaying the map.
tile_set(0, tiles);                  // 8 x 8 tiles, 64 bytes each
far_fill(cells, 0, 2);               // 2-byte lead read by hardware
tilemap_show(0, cells + 2, 104, 30); // map 0 is in front of map 1
tilemap_fill(0, 0);
tilemap_put(0, 5, 20, 1);               // tile 1 of set 0
tilemap_put(0, 6, 20, 3);               // tile 3 of set 0
tilemap_scroll(0, x, y);                // in pixels, after wait_frame()
```

From the back: bitmap, map 1, map 0, sprites. Colour 0 is see-through in all but
the bitmap, and all four share its coordinates and colours. A map does not wrap:
for an endless one, repeat its first 40 columns at the end, as `examples/tiles`
does. The two bytes before a map are its hidden first column, so leave them free.
The K2's tile map registers cannot be read back.

## PSG sound effects

```c
static const K2Note coin[] = {          // Hz, volume 0-15, frames
    {988, 12, 4}, {1319, 12, 6}, {1319, 6, 6}, {0, 0, 0}
};
init_psg();
psg_play(0, coin);                      // voices 0-2: tones, 3: noise
psg_update();                           // once per frame
```

`psg_tone` holds one note until told otherwise. All of it mixes with MP3 music.

## SID

```c
init_sid();
sid_voice(0, K2_SAW, 0, 8, 10, 6);      // wave, attack, decay, sustain, release
sid_note(0, 440);
sid_release(0);                         // later: let it fade
```

Voices 0-2 are the left SID, 3-5 the right one. `sid_write` reaches the filter and
everything else. The K2's SIDs run at 954,545 Hz, slower than a C64's: a C64 note
table sounds about a semitone flat, `sid_note` does not. See `examples/sid`.

## SAM2695 synth

```c
init_midi();
midi_instrument(0, 40);                 // channel 0 is a violin
midi_note(0, 60, 100);                  // middle C on, midi_note(0, 60, 0) is off
midi_note(9, 38, 100);                  // channel 9 is always drums

far_t song = sram_alloc(0x20000ul);
if (song && load_file("TUNE.BLOB", song, 0x20000ul) && midi_play(song, file_size()))
    while (midi_update())               // once per frame
        wait_frame();
sram_free(song);
```

Make songs with `python3 tools/smf2blob.py tune.mid -o TUNE.BLOB` (an unmodified
copy from Core2Test). A late frame does not slow the music down. See
`examples/midi`, which plays `RUDOLPH.BLOB` if it is on the card.

## OPL3 and VGM songs

```c
init_opl();
opl_note(0, 440);                       // 18 voices, a simple piano at first
opl_release(0);                         // later: let it fade

far_t song = sram_alloc(0x40000ul);
if (song && load_file("SONG.VGM", song, 0x40000ul) && vgm_play(song, file_size(), true))
    while (vgm_update())                // once per frame; true: loop for ever
        wait_frame();
sram_free(song);
```

`opl_voice` takes the register values of an AdLib instrument, and `opl_write`
reaches everything else. VGM songs must be for the OPL2 or OPL3 (YM3812, YM3526 or
YMF262). Many `.vgm` files are for other chips, and `vgm_play` refuses those. A
`.vgz` file is compressed: `gunzip -c song.vgz > SONG.VGM` on a PC. A song uses the
whole chip, so play effects on the PSG or SID.

`examples/opl` plays notes on four sounds and then `SONG.VGM`, an original song.
`examples/vgm` plays `PRELUDE.VGM`, a new arrangement of Bach's Prelude in C, whole or
with only half of the voices. Copy the songs to the card, or your own under the same
names. The scripts beside them made both, and both are under k2lib's license.
On a K2, notes from 262 to 3520 Hz were in tune by microphone. `SONG.VGM` and seven
other OPL3 songs played, and voices 0-8 and 9-17 were each heard on their own.

## Wi-Fi

For a K2 with a WizFi360 module. The module remembers one network and joins it at power-on,
so a program often only has to wait for the address.

```c
#include <k2.h>

int main(void)
{
    char ip[16];

    init_text();
    if (!init_wifi())
        printf("No reply from the Wi-Fi module\n");
    else if (wifi_address(ip, 10) ||                            // already on a network?
             (wifi_join("My network", "password", true) && wifi_address(ip, 10)))
        printf("Connected: %s\n", ip);
    else
        printf("Error %d: %s\n", wifi_error(), wifi_reply());

    for (;;)
        wait_frame();
}
```

| Call | What it does |
| --- | --- |
| `init_wifi()` | finds the module and ends an old connection. Call it first; it stays on the network |
| `wifi_join(name, password, save)` | joins a network. `save`: also at every power-on. `""` for no password |
| `wifi_leave(false)` | leaves the network until the next reset or power-on |
| `wifi_leave(true)` | leaves it, and stops joining at power-on. The password stays in the module |
| `wifi_reset()` | restarts the module, which then joins its saved network |
| `wifi_network(name)` | the network's name, to 33 bytes. `false`: not on one |
| `wifi_address(ip, seconds)` | the K2's address, to 16 bytes. Waits up to so many seconds for it |
| `tcp_open(host, port)` | connects to an address or a name |
| `tcp_send(data, length)` | sends bytes, up to 65,535 in one call |
| `tcp_close()` | ends the connection |
| `tcp_buffer(to, size)` | from now on, keeps what comes in here. `tcp_open` empties it |
| `tcp_wait(seconds)` | waits for more, and returns how many bytes the buffer has in all |

Those that can fail return `false` if they do. Then `wifi_error()` is one of these, and
`wifi_reply()` the module's last line:

| Error | | Meaning |
| --- | --- | --- |
| 1 | `K2_WIFI_TIMEOUT` | joining: the network did not answer |
| 2 | `K2_WIFI_PASSWORD` | joining: wrong password |
| 3 | `K2_WIFI_NOT_FOUND` | joining: no such network in range |
| 4 | `K2_WIFI_FAILED` | joining: anything else |
| 5 | `K2_WIFI_NO_REPLY` | the module does not answer |
| 6 | `K2_WIFI_REFUSED` | the module said `ERROR`, or nothing answers at that address |
| 7 | `K2_WIFI_BAD_NAME` | the name is empty, or something is too long |

- **They wait:** a join can take 40 seconds, `tcp_open` 25. Music stops meanwhile.
- **One connection at a time,** and what comes back is thrown away without a `tcp_buffer`.
- **No encryption:** others on the network can read what is sent.
- **2.4 GHz only,** and not networks that ask for a user name as well as a password.

## Printing

The K2 prints straight to a network printer, without a PC. The printer must know PCL and
listen on port 9100, as most office laser printers do. For others,
see [IPP](#printing-without-pcl-ipp) below.

```c
#include <k2.h>
#include <string.h>

#define ESC "\x1b"

static const char page[] =
    ESC "E"                                 // reset the printer
    ESC "(s1p36v0s3b4148T" "Hello World!\r\n\r\n"           // Univers, 36 point, bold
    ESC "(s0p12h0s0b4099T" "Printed by a Wildbits K2.\r\n"  // Courier, 12 per inch
    "\f"                                    // eject the page
    ESC "E";

int main(void)
{
    char ip[16];
    bool open = false;

    init_text();
    if (init_wifi() && wifi_address(ip, 10))
        for (char i = 0; i < 3 && !open; i++)               // a sleeping printer can miss one
            open = tcp_open("192.168.1.100", 9100);         // your printer's address
    if (open && tcp_send(page, strlen(page)))
        printf("Page sent\n");
    else
        printf("Error %d: %s\n", wifi_error(), wifi_reply());
    if (open)
        tcp_close();

    for (;;)
        wait_frame();
}
```

Plain text works too: end lines with `\r\n` and the page with `\f`. PCL adds commands that start
with ESC (`$1B`), such as these:

| Command | Effect |
| --- | --- |
| `ESC E` | reset |
| `ESC &l0O`, `ESC &l1O` | portrait, landscape |
| `ESC (s3B`, `ESC (s0B` | bold on, off |
| `ESC &d0D`, `ESC &d@` | underline on, off |
| `ESC &a8L` | left margin, in columns |

### The printer demo

`examples/printer` is a menu for all of this. It prints a page with text and a picture:

| Key | |
| --- | --- |
| J, L, F | join a network, leave it, leave and forget it |
| R, S | reset the module, show the status |
| A | enter the printer's address, `192.168.1.100` or `192.168.1.100:9100` |
| P | print the page |
| STOP | leave |

To start with your printer's address, change `PRINTER` at the top of `printer.c`.

### Printing the bitmap

A printer does not know the K2's palette, so `print_bitmap()` in the demo turns the picture
into black dots. Copy it into your own program:

1. The palette gives each colour a brightness: `(blue + 5 * green + 2 * red) / 8`.
2. Each pixel becomes 2 x 2 dots, and a 4 x 4 pattern of limits decides which are black.
   So greys become patterns, and colours print as greys.
3. Each row of 640 dots goes out as 80 bytes after `ESC *b80W`, at 150 dots per inch.

The picture is 4.3 x 3.2 inches, and the page about 41 KB. It took less than 30 seconds.

### If nothing prints

- **Error 6 at `tcp_open`:** check the printer's address, that it is on, and that port 9100
  ("raw" printing) is enabled in its settings.
- **The PC can print, the K2 cannot:** the router may keep Wi-Fi devices apart. On one mesh
  network, devices on the same band could not reach each other: it worked with the printer on
  5 GHz and the K2 on 2.4 GHz. A cable from the printer to the router should do as well.
- **It connects, but no page or odd characters come out:** the printer does not know PCL.
  Try [IPP](#printing-without-pcl-ipp).

## Printing without PCL: IPP

Most inkjets, and other printers made since about 2015, know no PCL text but do know IPP
Everywhere or AirPrint. For those the library draws the page itself, in the K2's font, and
sends it as a picture (PWG raster) over IPP. It asks the printer for its paper, colours and
resolution first, so the same program works on a colour inkjet and a black laser.

```c
#include <k2.h>

int main(void)
{
    char ip[16];

    init_text();
    if (!init_wifi() || !wifi_address(ip, 10))
        printf("No network: error %d\n", wifi_error());
    else
    {
        if (ipp_open("192.168.1.100", true))                // your printer's address
        {
            ipp_size(3);
            ipp_color(0, 0, 160);
            ipp_text("Hello World!\n");
            ipp_size(1);
            ipp_color(0, 0, 0);
            ipp_text("Printed by a Wildbits K2.\n");
            ipp_close();
        }
        if (ipp_error())
            printf("Error %d, status $%x, Wi-Fi %d\n", ipp_error(), ipp_status(), wifi_error());
        else
            printf("Printed\n");
    }
    for (;;)
        wait_frame();
}
```

| Call | What it does |
| --- | --- |
| `ipp_find(list, max)` | looks for printers on the network. Returns how many it put in the list |
| `ipp_open(printer, color)` | asks the printer what it can do. `"192.168.1.100"`, or with `:port` (631). `color` false: greys, fewer bytes |
| `ipp_text(text)` | prints. `\n` ends a line, `\f` a page. Long lines go on in the next one, full pages on the next |
| `ipp_size(n)` | 1 is 80 columns and 60 lines on Letter paper, 2 is 40 columns, up to 8. For whole lines |
| `ipp_color(r, g, b)` | 0 to 255 each. For whole lines |
| `ipp_bitmap(n)` | prints the 320 x 240 bitmap in its colours. 6 is as wide as the text, 6.4 inches; 1 is the smallest |
| `ipp_page()` | ends the page |
| `ipp_close()` | ends the job and waits for the printer's word. Always call it after printing |

`ipp_open`, `ipp_text`, `ipp_bitmap`, `ipp_page` and `ipp_close` return `false` after a
failure, and then nothing more is sent. `ipp_error()` tells why:

| Error | | Meaning |
| --- | --- | --- |
| 1 | `K2_IPP_WIFI` | the connection failed: see `wifi_error()` |
| 2 | `K2_IPP_NO_ANSWER` | it connected, but no useful answer came |
| 3 | `K2_IPP_NOT_IPP` | an HTTP error, whose number is `ipp_status()`, such as 404 |
| 4 | `K2_IPP_FORMAT` | the printer does not take PWG raster at 300 or 600 dots per inch |
| 5 | `K2_IPP_REFUSED` | `ipp_status()` is the IPP status. `$507`: busy, try again later |

`ipp_find()` lists only printers that `ipp_open()` can print on, by multicast DNS (Bonjour). It
takes about 6 seconds:

```c
static K2Printer list[8];
char n = ipp_find(list, 8);
for (char i = 0; i < n; i++)
    printf("%s at %s%s\n", list[i].name, list[i].address, list[i].color ? ", colour" : "");
if (n)
    ipp_open(list[0].address, true);
```

The order can differ each time. Networks that keep wireless devices apart, such as many guest
networks, hide printers from it. An empty list with `ipp_error()` 0 means that none answered.
`examples/find` lists the printers, and prints a page on the one whose number you press.

- **It sends while you print,** 2 KB at a time, so do not wait for a key within a page.
- **`true` from `ipp_close()`** means that the printer has the job, not that paper came out.
- **No encryption,** and no printers that insist on it or on a password.
- **Memory:** about 11 KB of the 31 KB, on top of the Wi-Fi calls: 6.7 KB of code, the rest buffers.
  `ipp_find()` adds about 3 KB.

`examples/ipp` prints a page with text, colours and the bitmap: set `PRINTER` at its top. In
colour that page is about 50 KB. It took 13 seconds from a K2 on 2026-12-28, on an HP
Smart Tank 5100.

## Sound test

`examples/music` turns the keyboard into a piano for the PSG, the SIDs and the
SAM2695, over an MP3, a WAV or a MIDI song. Its
[README](examples/music/README.md) lists the keys and what to listen for.

## Everything together

`examples/game` flies over a scrolling landscape collecting coins, with an MP3
from the card and PSG effects. On a K2 a whole 60-second round ran with no late
frame. It counts them, which is a good habit: at 60 frames a second there is time
for about 25,000 instructions, and the music takes roughly a quarter of that.
Drawing on the bitmap is what costs most, so redraw only what has changed.

`k2_reset()` leaves a program by restarting the K2, which brings back BASIC.

## Memory

| Address | Use |
| --- | --- |
| `$0022-$00BF` | oscar64 registers |
| `$00C0-$00DF` | `__zeropage` variables |
| `$00E0-$00E7` | driver arguments |
| `$00E8-$00FC` | file and MP3 modules |
| `$0200-$0FFF` | `init_mp3` puts the MP3 module here |
| up to `$1FFF` | native stack, growing down |
| `$2000-$3FFF` | driver (jump table at `$2000`) |
| `$4000-$BFFF` | program, variables, heap, C stack |
| `$C000-$DFFF` | RAM once flat memory is on; `init_sd` puts the file module here |
| `$E000-$FFFF` | RAM copy of flash, with the native vectors |
| `$010000-$011FFF` | scratch during `init_flat_mem` only |
| `$040000-$052BFF` | bitmap, once `init_bitmap` or `show_bitmap` is called |
| `$052C00-$0FFFFF` | `gfx_alloc` for sprites, tiles and maps |
| `$100000-$107580` | text and colour planes |
| `$108000-$1FFFFF` | shared pool for `sram_alloc`, `bitmap_alloc` and `bitmap_load` |

## Rules

- **Hardware registers:** use `io_read` / `io_write`. In flat mode `$Dxxx` is RAM.
- **Beyond 64 KB:** use the `far_` calls. C pointers are 16-bit. `far_copy(dst, src, len)`
  copies flat RAM to flat RAM directly, any length, with no buffer in between.
- **Bank switching is gone.** With flat RAM on, bank 0 ignores the MMU slots.
- **No kernel** after `init_flat_mem`: the library owns the interrupts.
- **Do not use** oscar64's `conio.h`, `getchar`/`gets`/`scanf`, file functions
  or `clock()`. They call C64 or X16 ROM. Use `open_file` and friends. `printf`, `puts`, `putchar` and
  `exit` are redirected; `printf` is limited to 511 characters per call.
- **No `-Os`, and no `#pragma optimize(size)`.** That code relies on 6502 address
  wraparound, which a native-mode 65816 does not do. `build.sh` refuses `-Os` and
  scans every build for the pattern (`tools/check816.py`).
- **Halving a signed number:** oscar64 `-O2` can get `n >> 1 >= limit` wrong when `n` is a
  global `int`: the comparison is then always false. Put the halving in a `__noinline`
  function, as `mouse_x()` does.

## Adding a driver call

1. Append a `jmp` to the table in `src/k2drv.asm`; never reorder it.
2. Return with 8-bit A/X/Y, `D = 0`, `DBR = 0`.
3. Add the wrapper in the `k2*.c` file it belongs to. If the driver touches memory through a
   caller's pointer, use `DRIVER_READS` / `DRIVER_WRITES`. Without them the
   compiler keeps stale copies of the caller's variables.

`tests/run_autotest.py` runs an oscar64 autotest in native mode, to recheck
the compiler after an update.

## Tested

On 2026-12-23, loaded over the debug port, these run on a K2: `hello`,
`examples/mp3`, `tests/filetest.c` and `tests/mp3stop.c` at `-O2`, and
`tests/selftest.c` at `-O0` to `-O3`. All pass in emulation at `-O0` to `-O3`
(`tests/run.sh`), which checks the bytes sent to the VS1053b; the
sound was confirmed on the K2 by ear and microphone. `examples/input` passed on
the K2 for every key on the built-in and a PS/2 keyboard, and both joystick ports
(PS/2 Shift and number pad characters: emulation only).
`tests/gfxtest.c`, `tests/spritetest.c`, `tests/tiletest.c`, `tests/psgtest.c`,
`examples/sprites`, `examples/tiles`, `examples/game`, `examples/midi`,
`examples/sid`, `load_picture` and `k2_reset` passed on the K2 too, at `-O2`.
`hello.pgz` also starts from the SD card. `examples/music`: scales on the PSG, SID and
SAM2695 were in tune by microphone, and `SONG.MP3` and a 22.05 kHz stereo WAV played
with no late frame. Left and right have not been confirmed by ear. `examples/opl`,
`examples/vgm` and `examples/files` also ran on the K2, see OPL3 and Files above.
`far_copy` came later and also worked on the K2, and so did `tests/spritetest.c` with
`sprites_batch`, sprites 64 to 127 and `sprite_flip`, `tests/linetest.c`,
and `tests/linemp3.c`: a minute of MP3 with 30 line interrupts a frame and none late.
`tests/crowdtest.c` and `examples/crowd` ran on it as well, with no frame late.
So did `tests/mousetest.c` and `examples/piano`, with a PS/2 mouse plugged in
directly, and the first of them also with a mouse and a keyboard on a Y cable.
`examples/printer` printed its page from the K2 on 2026-12-28 (Brother HL-L2460DW, first by way
of a relay on a PC, then directly), and `wifi_reset` joined the saved network again. Joining and
leaving a network from its menu worked there too. Wrong passwords, unknown networks and names
with special characters have run in emulation only, with `tests/wifitest.c`.
`tests/writetest.c` has run in emulation only. It writes many files, so do not run it
on a card you care about.

`tests/run.sh` also needs mkfs.fat, mtools, Pillow, and files from the author's
other projects: a 65816 core (`K2_CPU_DIR`) and a few Core2Test samples.

## License

MIT, see `LICENSE`. The font is in the public domain, see `src/font8x8.txt`.

Programs built with oscar64 may be distributed
[without any requirements](https://github.com/drmortalwombat/oscar64/issues/399);
its author would like a mention that they were built with it.
