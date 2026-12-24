// 128 balls from 64 hardware sprites, under a sky that changes colour on the
// way down. STOP (Esc) ends it and shows how it went.
#include <k2.h>

static far_t ball_pixels;

#define BALLS		128

static int		x[BALLS], y[BALLS];     // in quarter pixels
static signed char	dx[BALLS], dy[BALLS];
static K2Line	sky[31];
static char		shade[30][3];
static unsigned	seed = 1234;

static int random(int below)
{
	seed ^= seed << 7;
	seed ^= seed >> 9;
	seed ^= seed << 8;
	return seed % (unsigned)below;
}

// Colours 40 to 63: four balls in six shades each
static void make_balls(void)
{
	static const char	tint[4][3] = {{255, 90, 70}, {255, 210, 60}, {100, 230, 100}, {200, 120, 255}};
	char	art[256];
	for (char b = 0; b < 4; b++)
	{
		for (char s = 0; s < 6; s++)
			set_palette(40 + 6 * b + s, tint[b][0] / 8 * (s + 3), tint[b][1] / 8 * (s + 3), tint[b][2] / 8 * (s + 3));
		for (int i = 0; i < 256; i++)
		{
			int		u = 2 * (i & 15) - 15, v = 2 * (i >> 4) - 15;
			int		light = (u + 6) * (u + 6) + (v + 6) * (v + 6);  // from the top left
			char	s = light < 12 ? 5 : light < 60 ? 4 : light < 140 ? 3 : light < 260 ? 2 : light < 380 ? 1 : 0;
			art[i] = u * u + v * v < 250 ? 40 + 6 * b + s : 0;
		}
		far_write(ball_pixels + 256 * b, art, 256);
	}
}

int main(void)
{
	ball_pixels = gfx_alloc(1024);
	if (!ball_pixels)
		return 1;
	init_text();
	init_input();
	init_bitmap();
	make_balls();
	for (char i = 0; i < 30; i++)
	{
		shade[i][0] = 60 + 6 * i;
		shade[i][1] = 5 * i;
		shade[i][2] = i < 15 ? 40 - 2 * i : 6 * (i - 13);
		line_write(sky + i, 8 * i, 0xf0100dul, shade[i], 3);
	}
	line_end(sky + 30);
	for (char i = 0; i < BALLS; i++)
	{
		x[i] = random(4 * 304);
		y[i] = random(4 * 224);
		dx[i] = random(2) ? 1 + random(6) : -1 - random(6);
		dy[i] = random(2) ? 1 + random(6) : -1 - random(6);
	}

	crowd_use(0, 64);
	unsigned	frames = 0, late = 0, out = 0, last = frame_count();
	while (!key_down(K2_KEY_STOP))
	{
		for (char i = 0; i < BALLS; i++)
		{
			int		a = x[i] + dx[i], b = y[i] + dy[i];
			if ((unsigned)a > 4 * 304)
			{
				dx[i] = -dx[i];
				a = x[i];
			}
			if ((unsigned)b > 4 * 224)
			{
				dy[i] = -dy[i];
				b = y[i];
			}
			x[i] = a;
			y[i] = b;
			crowd_add(a >> 2, b >> 2, ball_pixels + ((unsigned)(i & 3) << 8), 16, 0);
		}
		out += crowd_show(sky);
		wait_frame();
		input_update();
		unsigned	now = frame_count();
		late += now - last - 1;
		last = now;
		frames++;
	}
	lines_show(0);
	wait_frame();
	show_text();
	printf("%u PICTURES, %u FRAMES LATE, %u BALLS LEFT OUT\n", frames, late, out);
	return 0;
}
