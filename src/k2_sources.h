// The library's C files. k2.h includes this, and it is here because oscar64 looks
// for them beside the file that names them. Only what a program uses ends up in it.
#pragma compile("k2.c")
#pragma compile("fat/k2_file.c")
#pragma compile("fat/k2_write.c")
#pragma compile("audio/k2_mp3.c")
#pragma compile("input/k2_input.c")
#pragma compile("gfx/k2_gfx.c")
#pragma compile("gfx/k2_sprite.c")
#pragma compile("gfx/k2_tile.c")
#pragma compile("audio/k2_psg.c")
#pragma compile("audio/k2_sid.c")
#pragma compile("audio/k2_midi.c")
#pragma compile("audio/k2_opl.c")
