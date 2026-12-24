// The sprite multiplexer. Each picture has a red square where every sprite must
// be, so any red is an error. PICTURE 0: 182 sprites of 16 pixels in 13 rows, 14 to
// a line. 1: 100 of all four sizes, scattered. 2: 40 in an uneven crowd and 8
// hardware sprites; with PLACES 3 that cannot work, and must show red. A sky gradient is merged in.
#include <k2.h>
#include "addresses.h"

#ifndef PICTURE
#define PICTURE		0
#endif
#ifndef PLACES
#define PLACES		8
#endif

static K2Line	sky[25];
static char		blue[24][3];

static unsigned	seed = 4321;

static int random(int below)
{
	seed ^= seed << 7;
	seed ^= seed >> 9;
	seed ^= seed << 8;
	return seed % (unsigned)below;
}

static int		px[CROWD_MAX], py[CROWD_MAX];
static char		size[CROWD_MAX];
static char		used[31][41];           // 8 x 8 cells, to keep the scattered ones apart

static char scatter(char want, bool all)
{
	char	n = 0;
	for (int t = 0; t < 4000 && n < want; t++)
	{
		char	s = all ? 1 + random(4) : 2;
		int		cx = random(41 - s), cy = random(31 - s);
		bool	ok = true;
		for (char j = 0; j < s; j++)
			for (char i = 0; i < s; i++)
				if (used[cy + j][cx + i])
					ok = false;
		if (!ok)
			continue;
		for (char j = 0; j < s; j++)
			for (char i = 0; i < s; i++)
				used[cy + j][cx + i] = 1;
		px[n] = 8 * cx - 3;             // some stick out at the edges
		py[n] = 8 * cy - 5;
		size[n] = 8 * s;
		n++;
	}
	return n;
}

int main(void)
{
	char	n = 0;
	init_text();
	init_bitmap();
	for (char i = 0; i < 4; i++)
		far_fill(K2_SPRITES + 1024 * i, i & 1 ? K2_YELLOW : K2_GREEN, 1024);
	for (char i = 0; i < 24; i++)
	{
		blue[i][0] = 60 + 8 * i;
		blue[i][1] = 5 * i;
		line_write(sky + i, 10 * i, 0xf0100dul, blue[i], 3);
	}
	line_end(sky + 24);

#if PICTURE == 0
	crowd_use(0, 64);
	for (char r = 0; r < 13; r++)
		for (char c = 0; c < 14; c++)
		{
			px[n] = 4 + 22 * c + (r & 1 ? 6 : 0);
			py[n] = 2 + 18 * r + (c & 1);
			size[n++] = 16;
		}
#elif PICTURE == 1
	crowd_use(40, 48);                  // across both halves
	n = scatter(100, true);
#else
	crowd_use(8, PLACES);
	n = scatter(40, false);
#endif
	for (char i = 0; i < n; i++)
		bitmap_box(px[i], py[i], size[i], size[i], K2_RED);

	char	dropped = 0;
	unsigned	worst = 0;
	for (unsigned f = 0; ; f++)
	{
		unsigned	t = frame_count();
		for (char i = 0; i < n; i++)
			crowd_add(px[i], py[i], K2_SPRITES + 1024 * (i & 3), size[i], 0);
		dropped = crowd_show(sky);
		t = frame_count() - t;
		if (t > worst)
			worst = t;
		if (f == 30)                    // on the hidden text screen
			printf("CROWD OF %d, LEFT OUT %d, FRAMES %u\n", n, dropped, worst);
		wait_frame();
	}
}
