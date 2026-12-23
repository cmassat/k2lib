// Plays K2TEST.MP3 from the SD card while the main loop keeps running.
#include <k2.h>

int main(void)
{
	init_text();
	text_goto(0, 6);
	if (!init_sd() || !init_mp3())
	{
		printf("setup failed: card %02x, mp3 %d\n", file_error(), mp3_error());
		return 1;
	}
	if (!stream_mp3("K2TEST.MP3"))
	{
		printf("cannot play: file %02x, mp3 %d\n", file_error(), mp3_error());
		return 1;
	}
	printf("PLAYING K2TEST.MP3, %lu BYTES\n", file_size());

	unsigned	start = frame_count(), shown = 0xffff;
	while (mp3_update())
	{
		unsigned	seconds = (frame_count() - start) / 60;
		if (seconds != shown)
		{
			shown = seconds;
			text_goto(0, 10);
			printf("%u seconds ", seconds);
		}
		wait_frame();
	}
	text_goto(0, 12);
	if (mp3_error())
		printf("STOPPED: mp3 error %d\n", mp3_error());
	else
		puts("FINISHED");
	return 0;
}
