// An MP3 from the SD card with 30 line interrupts in every frame. The card and
// the decoder must not notice.
#include <k2.h>

static K2Line	list[31];
static char		sky[24][3], sprites[64];    // these sprites are all off

int main(void)
{
	init_text();
	init_bitmap();
	show_text();
	text_goto(0, 6);
	K2Line *	at = list;
	for (char s = 0; s < 24; s++)
	{
		sky[s][0] = 10 * s;
		line_write(at++, 10 * s, 0xf0100dul, sky[s], 3);
		if (s % 4 == 1)
			line_write(at++, 10 * s, 0xf01900ul, sprites, 64);
	}
	line_end(at);
	lines_show(list);

	if (!init_sd() || !init_mp3() || !stream_mp3("K2TEST.MP3"))
	{
		printf("BAD setup: file %02x, mp3 %d\n", file_error(), mp3_error());
		return 1;
	}
	unsigned	last = frame_count(), late = 0;
	while (mp3_update())
	{
		wait_frame();
		unsigned	now = frame_count();
		if (now - last > 1)
			late++;
		last = now;
	}
	printf("mp3 error %d, late frames %u\n", mp3_error(), late);
	puts("LINEMP3 DONE");
	return 0;
}
