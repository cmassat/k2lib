// Plays PRELUDE.VGM from the SD card: whole, or only one half of the OPL3, to hear
// what each half does. Any OPL2 or OPL3 .vgm file with that name will do.
#include <k2.h>

#define ROOM 0x40000ul
static far_t song_data;


static const char * const	names[3] = {"ALL VOICES", "ONLY VOICES 0-8", "ONLY VOICES 9-17"};

static void status(const char * text)
{
	text_goto(3, 18);
	printf("%-32s", text);
}

// Take the key-on bit out of every note that command (0x5e lower half, 0x5f upper
// half) starts. It stops at the end mark, or at a command OPL songs do not use.
static void silence(far_t song, unsigned long size, char command)
{
	unsigned long	at = 0;
	far_read(&at, song + 0x34, 4);
	at += 0x34;
	while (at + 3 <= size)
	{
		char	c[3];
		far_read(c, song + at, 3);
		if (c[0] == 0x5e || c[0] == 0x5f || c[0] == 0x5a)
		{
			char	half = c[0] == 0x5f ? 0x5f : 0x5e;
			if (half == command && c[1] >= 0xb0 && c[1] <= 0xb8)
				far_poke(song + at + 2, c[2] & 0xdf);
			at += 3;
		}
		else if (c[0] == 0x61)
			at += 3;
		else if (c[0] == 0x62 || c[0] == 0x63 || (c[0] & 0xf0) == 0x70)
			at++;
		else
			return;
	}
}

static bool start(char which)
{
	status("LOADING");
	if (!load_file("PRELUDE.VGM", song_data, ROOM))
	{
		status(file_error() == K2_FILE_NOT_FOUND ? "PRELUDE.VGM IS NOT ON THE CARD" : "CARD ERROR");
		return false;
	}
	if (which)
		silence(song_data, file_size(), which == 1 ? 0x5f : 0x5e);
	if (!vgm_play(song_data, file_size(), false))
	{
		status("NOT AN OPL2 OR OPL3 SONG");
		return false;
	}
	status(names[which]);
	return true;
}

int main(void)
{
	song_data = sram_alloc(ROOM);
	if (!song_data)
		return 1;
	init_text();
	init_input();
	init_opl();
	init_sd();
	text_goto(3, 6);
	puts("VGM PLAYER\n");
	puts("   PRELUDE IN C, J. S. BACH\n");
	for (char i = 0; i < 3; i++)
		printf("   %d  %s\n", i + 1, names[i]);
	puts("   0  STOP\n\n   STOP (ESC)  LEAVE");

	bool		playing = false;
	unsigned	begun = 0, shown = 0;
	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		if (playing && !vgm_update())
		{
			playing = false;
			status("FINISHED");
		}
		input_update();
		char	c = key_get();
		if (c >= '0' && c <= '3')
		{
			vgm_stop();
			playing = false;
			if (c == '0')
				status("STOPPED");
			else
				playing = start(c - '1');
			begun = frame_count();
			shown = 0xffff;
		}
		unsigned	seconds = (frame_count() - begun) / 60;
		if (playing && seconds != shown)
		{
			shown = seconds;
			text_goto(3, 20);
			printf("%u S  ", seconds);
		}
	}
	vgm_stop();
	k2_reset();
	return 0;
}
