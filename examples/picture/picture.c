// Bitmap graphics: 1 draws, 2 loads TESTCARD.K2P from the SD card, 3 shows the
// text screen again, STOP restarts the K2.
//   python3 tests/mktestcard.py card.png && python3 tools/mkpic.py card.png TESTCARD.K2P
#include <k2.h>

static void draw(void)
{
	init_bitmap();
	bitmap_frame(0, 0, 320, 240, K2_WHITE);
	bitmap_frame(8, 8, 304, 224, K2_RED);

	for (char i = 0; i < 10; i++)           // the named colours
		bitmap_box(20 + 28 * i, 20, 26, 20, i);
	for (char r = 0; r < 6; r++)            // K2_RGB
		for (char g = 0; g < 6; g++)
			for (char b = 0; b < 6; b++)
				bitmap_box(20 + 47 * r + 7 * b, 48 + 7 * g, 7, 7, K2_RGB(r, g, b));
	for (char i = 0; i < 24; i++)           // K2_GRAY
		bitmap_box(20 + 11 * i, 96, 11, 12, K2_GRAY(i));

	for (int i = 0; i <= 280; i += 14)
		bitmap_line(160, 225, 20 + i, 120, K2_RGB(5, i / 60, 0));
}

int main(void)
{
	init_text();
	init_input();
	text_goto(2, 8);
	puts("1 DRAW   2 PICTURE   3 TEXT   STOP RESTARTS THE K2");
	bool	sd = init_sd();
	draw();

	for (;;)
	{
		input_update();
		switch (key_get())
		{
		case '1':
			draw();
			break;
		case '2':
			if (sd && load_picture("TESTCARD.K2P"))
				show_bitmap();
			else
			{
				show_text();
				printf("  no picture: error %02x\n", file_error());
			}
			break;
		case '3':
			show_text();
			break;
		case K2_CH_STOP:
			k2_reset();
		}
		wait_frame();
	}
}
