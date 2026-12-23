#include "k2_internal.h"

// ---- Mouse calls. k2_input.c reads the mouse, in input_update().

static const char arrow[] =         // # white, . dark
	".           "
	"..          "
	".#.         "
	".##.        "
	".###.       "
	".####.      "
	".#####.     "
	".######.    "
	".#######.   "
	".########.  "
	".#####..... "
	".##.##.     "
	".#. .##.    "
	"..  .##.    "
	".    .##.   "
	"     ....   ";

void mouse_show(bool on)
{
	init_flat_mem();
	if (on)
	{
		for (char y = 0; y < 16; y++)
			for (char x = 0; x < 16; x++)
			{
				char	c = x < 12 ? arrow[12 * y + x] : ' ';
				far_poke(MOUSE_IMAGE + 16 * y + x, c == '#' ? 0xff : c == '.' ? 0x40 : 0);
			}
		k2_mouse_place(k2_mouse_x, k2_mouse_y);
	}
	far_poke(MOUSE_CTRL, on ? 1 : 0);
}

bool mouse_found(void)
{
	return k2_mouse_channel != 0xff;
}

void mouse_move(int x, int y)
{
	k2_mouse_place(2 * x, 2 * y);
}

// Not inline: oscar64 -O2 then gets signed comparisons with these wrong, such as
// mouse_y() >= top (it tests the high byte with cpx #0, bcs, which always branches).
__noinline int mouse_x(void)
{
	return k2_mouse_x >> 1;
}

__noinline int mouse_y(void)
{
	return k2_mouse_y >> 1;
}

bool mouse_down(char button)
{
	return (k2_mouse_now & button) != 0;
}

bool mouse_clicked(char button)
{
	return (k2_mouse_new & button) != 0;
}
