// SAM2695 synth: a few instruments, then a song from the SD card. SPACE skips
// ahead, STOP (Esc) leaves. Make songs with: tools/smf2blob.py tune.mid -o TUNE.BLOB
#include <k2.h>

#define ROOM 0x20000ul
static far_t song_data;

#ifndef SONG
#define SONG	"RUDOLPH.BLOB"
#endif

struct Sound
{
	char			program;
	const char *	name;
};

static const Sound sounds[] = {
	{0, "PIANO"}, {11, "VIBRAPHONE"}, {40, "VIOLIN"}, {56, "TRUMPET"}, {73, "FLUTE"}
};

// False if a key asks to go on.
static bool pause(char frames)
{
	for (char i = 0; i < frames; i++)
	{
		wait_frame();
		input_update();
		if (key_get() == ' ' || key_down(K2_KEY_STOP))
			return false;
	}
	return true;
}

static void play_sounds(void)
{
	static const char	notes[4] = {60, 64, 67, 72};
	static const char	drums[8] = {36, 42, 38, 42, 36, 36, 38, 49};

	for (char s = 0; s < 5; s++)
	{
		printf("   %s\n", sounds[s].name);
		midi_instrument(0, sounds[s].program);
		for (char i = 0; i < 4; i++)
		{
			midi_note(0, notes[i], 100);
			bool	more = pause(20);
			midi_note(0, notes[i], 0);
			if (!more)
				return;
		}
	}
	puts("   DRUMS");
	for (char i = 0; i < 8; i++)
	{
		midi_note(9, drums[i], 100);
		if (!pause(15))
			return;
	}
}

int main(void)
{
	song_data = sram_alloc(ROOM);
	if (!song_data)
		return 1;
	init_text();
	init_input();
	init_midi();
	text_goto(0, 6);
	puts("   SAM2695 SYNTH\n");
	play_sounds();

	if (!init_sd() || !load_file(SONG, song_data, ROOM))
		printf("\n   NO SONG: ERROR %02x\n", file_error());
	else if (!midi_play(song_data, file_size()))
		puts("\n   NOT A SONG FILE");
	else
	{
		puts("\n   PLAYING " SONG);
		unsigned	start = frame_count();
		while (midi_update() && !key_down(K2_KEY_STOP))
		{
			wait_frame();
			input_update();
		}
		midi_stop();
		printf("   DONE AFTER %u FRAMES\n", frame_count() - start);
	}
	return 0;
}
