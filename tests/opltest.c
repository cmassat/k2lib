// OPL3 notes and VGM songs. TEST.VGM, made by mkcard.py, has every awkward thing a song
// can have, and is loaded across a 64 KB boundary. tests/run.sh checks the registers.
#include <k2.h>
#include "addresses.h"

#define SONG	(K2_MUSIC + 0xff40)

static void check(const char * what, bool ok)
{
	printf("%s %s\n", ok ? "ok  " : "BAD ", what);
}

static unsigned play(unsigned most)     // frames until it ends
{
	unsigned	start = frame_count();
	while (vgm_update() && frame_count() - start < most)
		wait_frame();
	return frame_count() - start;
}

int main(void)
{
	init_text();
	text_goto(0, 6);
	init_opl();
	check("card", init_sd() && load_file("TEST.VGM", SONG, 0x10000));
	unsigned long	size = file_size();
	check("not a song", !vgm_play(SONG + 1, size, false) && !vgm_update());
	check("too short", !vgm_play(SONG, 0x7f, false));
	far_poke(SONG + 0x50, 0);
	check("no OPL", !vgm_play(SONG, size, false));
	far_poke(SONG + 0x50, 1);

	check("plays", vgm_play(SONG, size, false));
	unsigned	n = play(400);
	printf("%u frames\n", n);
	check("length", n >= 119 && n <= 124);
	check("ended", !vgm_update());

	check("loops", vgm_play(SONG, size, true) && play(300) >= 300 && vgm_update());
	vgm_stop();
	check("stopped", !vgm_update());

	// A song of nothing but an end mark must not loop for ever.
	far_poke(SONG + 0x80, 0x66);
	far_poke(SONG + 0x1c, 0);
	check("empty loop", vgm_play(SONG, size, true) && !vgm_update());

	init_opl();
	opl_note(0, 440);
	opl_note(4, 262);
	opl_note(17, 6200);
	opl_note(9, 20);
	opl_pitch(9, 1000);
	opl_note(10, 440);
	opl_release(10);
	opl_note(1, 65535);
	opl_note(18, 440);                  // no such voice
	puts("OPLTEST DONE");
	return 0;
}
