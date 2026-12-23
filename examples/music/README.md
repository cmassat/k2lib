# Sound test

`music.pgz` plays every sound chip k2lib supports. Copy it to the main folder of the
SD card with `SONG.MP3`, `SONG.WAV` and `SONG.BLOB`, and start it from the K2.
The songs are optional, and you can replace them with your own.

| Key | What it does |
| --- | --- |
| F1, F3, F5 | PSG, SID, SAM2695: the two letter rows are a piano |
| Left, right | next sound: voice, waveform, or one of 128 instruments and a drum kit |
| Up, down | octave |
| Tab | both speakers, left, right (SID and SAM2695) |
| Space | play a C major scale |
| F7 | songs: 1 MP3, 2 WAV, 3 MIDI, 0 stop. They keep playing on the other pages |
| STOP (Esc) | leave |

## Your own songs

- **MP3**: name it `SONG.MP3`. Constant bit rate is safest.
- **WAV**: name it `SONG.WAV`. 16-bit, at most 22.05 kHz stereo: CD quality is too
  much for the released 6 MHz core and plays slowly. To convert:
  `ffmpeg -i in.wav -ar 22050 -c:a pcm_s16le SONG.WAV`
- **MIDI**: convert it on a PC with
  `python3 tools/smf2blob.py tune.mid -o SONG.BLOB`, at most 256 KB.

`mksongs.py` made the songs in the release; they are original and under k2lib's
license.

## What to listen for

1. **PSG (F1)**: is the scale in tune? Do the three voices sound alike, and does a
   three-note chord play cleanly?
2. **SID (F3)**: do all five sounds work? With Tab, does LEFT come from the left
   speaker and RIGHT from the right? Is the volume the same on both?
3. **SAM2695 (F5)**: do the instruments match their names? Do the drums (press left
   once from Grand Piano) sound right? Does Tab move the sound?
4. **MP3 and WAV (F7)**: SONG starts with one beep on the left, then two on the
   right. Are there any skips, clicks or changes of speed?
5. **MIDI (F7, 3)**: do the piano, bass, strings and drums keep time together?
6. **Everything together**: start a song, then play each chip over it. Does the song
   stay steady? Is any chip much louder or softer than the others?
7. **Anything else**: hanging notes, noise when silent, clicks at the start or end.

The PSG and SID calls take whole Hz, so low notes can be up to about 5 cents off,
and the PSG's own steps are coarse near the top: up to about 15 cents.

Please report at https://github.com/cmassat/k2lib/issues with the K2's core version,
the page and sound, and what you heard.
