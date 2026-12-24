// Line interrupt test. The checks also print the raster rows at which writes
// arrived: 45 + 2 * line, but line 0 comes early, in the vertical blank. Then a picture for 6 seconds: a sky in 24 colours, and the same 8
// sprites in 6 rows, each filling its white frames.
#include <k2.h>
#include "addresses.h"

#define BACK		0xf0100dul
#define SPRITES		0xf01900ul
#define RAST_ROW	0xf0101aul

static int	failed;

static void check(const char * name, bool ok)
{
	printf("%s %s\n", ok ? "ok  " : "BAD ", name);
	if (!ok)
		failed++;
}

static K2Line	list[40], other[2];
static char		value[6] = {1, 2, 3, 4, 5, 6}, nine = 9;
static char		sky[24][3], rows[6][64], high[8], back[8];

// The row at which the background's blue becomes v
static int arrival(char v)
{
	int		at;
	for (unsigned i = 0; i < 10000; i++)
		if (far_peek(BACK) == v)
		{
			far_read(&at, RAST_ROW, 2);
			return at;
		}
	return -1;
}

int main(void)
{
	static const char	line[6] = {0, 20, 60, 100, 101, 239};
	int					row[6];
	bool				ok;

	init_text();
	text_goto(0, 4);
	init_bitmap();

	for (char i = 0; i < 6; i++)
		line_write(list + i, line[i], BACK, value + i, 1);
	line_end(list + 6);
	lines_show(list);
	wait_frame();
	wait_frame();
	unsigned	f = frame_count();
	row[0] = arrival(1);
	row[1] = arrival(2);
	row[2] = arrival(3);
	row[4] = arrival(5);
	row[5] = arrival(6);
	check("all in one frame", frame_count() - f <= 1);
	printf("     rows %d %d %d %d %d\n", row[0], row[1], row[2], row[4], row[5]);
	ok = true;
	for (char i = 0; i < 6; i++)
		if (i != 3 && (row[i] < (i ? 43 + 2 * line[i] : 0) || row[i] > 51 + 2 * line[i]))
			ok = false;
	check("at the right rows", ok);

	line_write(other, 100, BACK, &nine, 1);
	line_end(other + 1);
	lines_show(other);
	wait_frame();
	wait_frame();
	ok = true;
	for (int i = 0; i < 300; i++)
		ok = ok && far_peek(BACK) == 9;
	check("another list", ok);

	// The interrupt uses sprites 0-7 while the program writes sprite 100
	for (char i = 0; i < 64; i++)
		rows[0][i] = i & 7 ? i : 0;
	for (char i = 0; i < 8; i++)
	{
		line_write(list + i, 10 + 28 * i, SPRITES, rows[0], 64);
		high[i] = i ? 0x30 + i : 0;
	}
	line_write(list + 8, 230, SPRITES + 8 * 40, high, 8);
	list[8].half = 0x40;                        // so this is sprite 104
	line_end(list + 9);
	sprite_image(100, K2_SPRITES, 32);
	sprite_show(100);
	lines_show(list);
	f = frame_count();
	ok = true;
	int		n = 0;
	while (frame_count() - f < 60)
	{
		sprite_move(100, n & 255, 50);
		sprite_move(9, 7, 9);
		n++;
	}
	lines_show(0);
	wait_frame();
	wait_frame();
	far_read(back, SPRITES + 56, 8);
	for (char i = 0; i < 8; i++)
		ok = ok && back[i] == rows[0][56 + i];
	check("low sprites written", ok);
	volatile char *	io = (volatile char *)0x0001;
	check("half switched back", !(*io & 0x40));
	*io |= 0x40;
	far_read(back, SPRITES + 8 * 40, 8);
	ok = true;
	for (char i = 0; i < 8; i++)
		ok = ok && back[i] == high[i];
	far_read(back, SPRITES + 8 * 36, 8);
	*io &= 0xbf;
	check("high sprite written", ok);
	n = ((n - 1) & 255) + 32;
	check("sprite 100 undisturbed", back[0] == 1 && back[4] == (char)n && back[5] == n >> 8 && back[6] == 82);

	far_poke(BACK, 77);
	wait_frame();
	wait_frame();
	check("stopped", far_peek(BACK) == 77);

	// The picture
	sprite_hide(100);
	far_fill(K2_SPRITES, K2_YELLOW, 256);
	K2Line *	at = list;
	for (char s = 0; s < 24; s++)
	{
		sky[s][0] = 80 + 7 * s;
		sky[s][1] = 7 * s;
		sky[s][2] = 0;
		line_write(at++, 10 * s, BACK, sky[s], 3);
		if (s % 4 == 1)                         // lines 10, 50, 90...
		{
			char	r = s / 4;
			for (char i = 0; i < 8; i++)
			{
				int		x = 20 + 34 * i + 4 * r, y = 40 * r + 14;
				char *	p = rows[r] + 8 * i;
				bitmap_frame(x - 1, y - 1, 18, 18, K2_WHITE);
				p[0] = 0x41;
				p[1] = (char)K2_SPRITES;
				p[2] = (char)(K2_SPRITES >> 8);
				p[3] = (char)(K2_SPRITES >> 16);
				p[4] = (char)(x + 32);
				p[5] = (char)((x + 32) >> 8);
				p[6] = (char)(y + 32);
				p[7] = 0;
			}
			line_write(at++, 10 * s, SPRITES, rows[r], 64);
		}
	}
	line_end(at);
	lines_show(list);
	for (int i = 0; i < 360; i++)
		wait_frame();
	lines_show(0);

	show_text();
	if (failed)
		printf("LINETEST FAILED: %d\n", failed);
	else
		puts("LINETEST PASSED");
	return 0;
}
