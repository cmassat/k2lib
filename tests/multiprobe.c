// Can one sprite be shown several times in a frame? Eight sprites start in the
// top row. At line 60 they are moved to just below, each with a different
// number of lines to spare: 0, 1, 2, 3, 4, 6, 8, 12. At line 130 they are moved
// again, to line 150, with another image and 8 pixels to the right.
//
// Three rows of filled frames: VICKY reads the sprite registers while it draws,
// so sprites can be multiplexed. One row: once per frame, so they cannot. The
// background is blue while the registers are written. White ticks at the left:
// one every 10 lines, longer every 50.
//
// Result on a K2, 2026-12-23: three complete rows, so multiplexing works, and one
// line to spare was enough. Needs real hardware: the emulator has no beam.
#include <k2.h>
#include "addresses.h"

#define SPRITES		0xf01900ul
#define RAST_ROW	0xf0101aul
#define RAST_TOP	40          // about: bitmap line n is rows RAST_TOP + 2n and + 1

static const char	spare[8] = {0, 1, 2, 3, 4, 6, 8, 12};
static char			set[3][64];

static void wait_line(int line)
{
	unsigned	row, again, want = RAST_TOP + 2 * line;
	do
	{
		far_read(&row, RAST_ROW, 2);
		far_read(&again, RAST_ROW, 2);
	} while (row != again && row + 1 != again || row < want || row > want + 40);
}

int main(void)
{
	init_text();
	init_bitmap();
	far_fill(K2_SPRITES, K2_YELLOW, 256);
	far_fill(K2_SPRITES + 256, K2_CYAN, 256);

	for (char s = 0; s < 3; s++)
		for (char i = 0; i < 8; i++)
		{
			int		x = 30 + 34 * i + (s == 2 ? 8 : 0);
			int		y = s == 0 ? 20 : s == 1 ? 60 + spare[i] : 150;
			far_t	at = K2_SPRITES + (s == 2 ? 256 : 0);
			char *	r = set[s] + 8 * i;
			bitmap_frame(x - 1, y - 1, 18, 18, K2_WHITE);
			x += 32;
			y += 32;
			r[0] = 0x41;                // on, 16 x 16
			r[1] = (char)at;
			r[2] = (char)(at >> 8);
			r[3] = (char)(at >> 16);
			r[4] = (char)x;
			r[5] = (char)(x >> 8);
			r[6] = (char)y;
			r[7] = (char)(y >> 8);
		}
	for (int y = 0; y < 240; y += 10)
		bitmap_box(0, y, y % 50 ? 6 : 14, 1, K2_WHITE);

	for (;;)
	{
		wait_frame();
		far_write(SPRITES, set[0], 64);
		wait_line(60);
		far_poke(0xf0100dul, 255);
		far_write(SPRITES, set[1], 64);
		far_poke(0xf0100dul, 0);
		wait_line(130);
		far_poke(0xf0100dul, 255);
		far_write(SPRITES, set[2], 64);
		far_poke(0xf0100dul, 0);
	}
}
