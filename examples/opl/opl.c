// The OPL3: a scale on each of four sounds, a chord, then SONG.VGM from the SD card
// until it ends or STOP is pressed. Any OPL2 or OPL3 .vgm file under 256 KB will do.
#include <k2.h>

#define ROOM 0x40000ul
static far_t song_data;

static void rest(char frames)
{
	while (frames--)
		wait_frame();
}

int main(void)
{
	song_data = sram_alloc(ROOM);
	if (!song_data)
		return 1;
	static const K2OplVoice		sounds[4] = {
		{{0x01, 0x1a, 0xf2, 0x54, 0}, {0x01, 0x04, 0xf2, 0x75, 0}, 6},
		{{0x22, 0x18, 0xf0, 0x06, 0}, {0x21, 0x08, 0xf0, 0x07, 0}, 1},
		{{0x07, 0x18, 0xf3, 0x33, 0}, {0x02, 0x06, 0xf2, 0x24, 0}, 0},
		{{0x21, 0x16, 0x72, 0x14, 0}, {0x21, 0x06, 0x81, 0x16, 0}, 14}
	};
	static const char * const	names[4] = {"PIANO", "ORGAN", "BELL", "BRASS"};
	static const unsigned		scale[8] = {262, 294, 330, 349, 392, 440, 494, 523};

	init_text();
	init_input();
	init_opl();
	text_goto(0, 6);
	puts("   OPL3\n");

	for (char s = 0; s < 4; s++)
	{
		printf("   %s\n", names[s]);
		opl_voice(0, &sounds[s]);
		for (char i = 0; i < 8; i++)
		{
			opl_note(0, scale[i]);
			rest(12);
		}
		opl_release(0);
		rest(20);
	}

	puts("   CHORD\n");
	for (char i = 0; i < 6; i++)            // one voice in each half of the chip
	{
		char	voice = i & 1 ? 9 + i : i;
		opl_voice(voice, &sounds[1]);
		opl_note(voice, scale[i >> 1 << 1] >> (i & 1));
		rest(10);
	}
	rest(40);
	for (char i = 0; i < 18; i++)
		opl_release(i);
	rest(30);

	if (!init_sd() || !load_file("SONG.VGM", song_data, ROOM))
		printf("   CANNOT LOAD SONG.VGM: ERROR %02x\n", file_error());
	else if (!vgm_play(song_data, file_size(), false))
		puts("   SONG.VGM IS NOT FOR THE OPL2 OR OPL3");
	else
	{
		puts("   PLAYING SONG.VGM");
		while (vgm_update())
		{
			wait_frame();
			input_update();
			if (key_down(K2_KEY_STOP))
				vgm_stop();
		}
		puts("   SONG FINISHED");
	}
	puts("\n   OPL DONE");
	return 0;
}
