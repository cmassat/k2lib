// Stops, restarts and interrupts K2TEST.MP3. Listen: each PLAY must start from
// the beginning of the song, and each STOP must go quiet at once.
#include <k2.h>

#ifndef PLAY_FRAMES
#define PLAY_FRAMES	360
#endif

static char	head[4];

// False if playback ended or failed before its time.
static bool play(const char * what)
{
	printf("PLAY %s\n", what);
	if (!stream_mp3("K2TEST.MP3"))
		return false;
	unsigned	start = frame_count();
	while (frame_count() - start < PLAY_FRAMES)
	{
		if (!mp3_update())
			return false;
		wait_frame();
	}
	return true;
}

static void quiet(void)
{
	for (char i = 0; i < 120; i++)
		wait_frame();
}

static void check(const char * name, bool ok)
{
	printf("%s %s (mp3 %d, file %d)\n", ok ? "ok  " : "BAD ", name, mp3_error(), file_error());
}

int main(void)
{
	init_text();
	text_goto(0, 6);
	if (!init_sd() || !init_mp3())
	{
		puts("BAD  setup");
		return 1;
	}
	check("first play", play("1"));
	stop_mp3();
	check("stopped", !mp3_update() && !mp3_error());
	quiet();
	check("play after stop", play("2"));
	check("play without stop", play("3, straight from 2"));
	check("read refused while playing", read_file(head, 4) == 0);
	check("open ends playback", open_file("K2TEST.MP3") && !mp3_update());
	check("file reads normally", read_file(head, 4) == 4 && head[0] == 0xff && head[1] == 0xfb);
	close_file();
	stop_mp3();
	stop_mp3();
	quiet();
	check("missing file", !stream_mp3("nosuch.mp3") && file_error() == K2_FILE_NOT_FOUND);
	check("play after an error", play("4"));
	stop_mp3();
	puts("MP3STOP DONE");
	return 0;
}
