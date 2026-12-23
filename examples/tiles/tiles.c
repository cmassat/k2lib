// Two tile maps scrolling at different speeds behind a ship. Hold a direction on
// a joystick, WASD or the arrow keys to fly; the ground pushes the ship up.
// STOP (Esc) ends the demo.
#include <k2.h>

// The land repeats every LOOP tiles. The map holds one screen more than that, so
// the scroll position can jump back to 0 without a visible seam.
#define LOOP	64
#define W		(LOOP + 40)
#define H		30

enum Tile { SKY, GRASS, EARTH, ROCK, SLOPE_UP, SLOPE_DOWN };

static const char ground[LOOP] = {      // height in tiles
	7, 7, 7, 7, 7, 7, 7, 7, 6, 6, 6, 5, 5, 5, 6, 6,
	6, 7, 7, 8, 8, 8, 9, 8, 8, 8, 7, 7, 6, 5, 5, 4,
	3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 4, 4,
	4, 3, 3, 2, 2, 2, 1, 2, 2, 2, 3, 3, 4, 5, 5, 6
};

static const char mountains[LOOP] = {
	6, 7, 8, 9, 10, 11, 12, 13, 14, 13, 12, 11, 10, 9, 8, 7,
	6, 5, 5, 6, 7, 8, 9, 10, 11, 10, 9, 8, 7, 7, 8, 9,
	10, 11, 12, 13, 14, 15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5,
	6, 7, 8, 9, 10, 11, 12, 11, 10, 9, 8, 7, 6, 5, 4, 5
};

static const char ship_art[] =
	"                "
	"                "
	"##              "
	"####            "
	" -####          "
	" -######        "
	"**#########     "
	"***####oooo###  "
	"***####ooooo####"
	"**############  "
	" -######        "
	" -####          "
	"####            "
	"##              "
	"                "
	"                ";

static void make_tiles(void)
{
	far_fill(K2_TILES, 0, 64);
	for (char y = 0; y < 8; y++)
		for (char x = 0; x < 8; x++)
		{
			char	at = 8 * y + x;
			char	speck = (x * 5 + y * 3) & 7;
			char	earth = speck == 0 ? K2_RGB(1, 1, 0) : K2_RGB(2, 1, 0);
			char	rock = speck == 1 ? K2_RGB(1, 1, 3) : K2_RGB(1, 1, 2);
			far_poke(K2_TILES + 64 * GRASS + at, y < 3 ? K2_RGB(0, 4 - (x & 1), 0) : earth);
			far_poke(K2_TILES + 64 * EARTH + at, earth);
			far_poke(K2_TILES + 64 * ROCK + at, rock);
			far_poke(K2_TILES + 64 * SLOPE_UP + at, x + y >= 7 ? rock : 0);
			far_poke(K2_TILES + 64 * SLOPE_DOWN + at, y >= x ? rock : 0);
		}
	tile_set(0, K2_TILES);
}

static void make_maps(void)
{
	tilemap_show(0, K2_MAPS + 2, W, H);
	tilemap_show(1, K2_MAPS + 0x2002, W, H);
	tilemap_fill(0, SKY);
	tilemap_fill(1, SKY);
	for (int x = 0; x < W; x++)
	{
		char	i = x % LOOP, top = H - ground[i];
		tilemap_put(0, x, top, GRASS);
		for (char y = top + 1; y < H; y++)
			tilemap_put(0, x, y, EARTH);

		top = H - 2 - mountains[i];
		tilemap_put(1, x, top, mountains[(i + 1) % LOOP] > mountains[i] ? SLOPE_UP : SLOPE_DOWN);
		for (char y = top + 1; y < H; y++)
			tilemap_put(1, x, y, ROCK);
	}
}

int main(void)
{
	int			x = 60, y = 60, hits = 0;
	unsigned	scroll = 0, frames = 0;

	init_input();
	init_bitmap();
	for (char i = 0; i < 24; i++)           // sky, dark at the top
		bitmap_box(0, 10 * i, 320, 10, K2_RGB(i / 8, i / 8, 2 + i / 8));
	make_tiles();
	make_maps();

	for (int i = 0; ship_art[i]; i++)
	{
		char	c = 0;
		switch (ship_art[i])
		{
		case '#': c = K2_GRAY(20); break;
		case '-': c = K2_RED; break;
		case 'o': c = K2_CYAN; break;
		case '*': c = K2_ORANGE; break;
		}
		far_poke(K2_SPRITES + i, c);
	}
	sprite_image(0, K2_SPRITES, 16);
	sprite_move(0, x, y);
	sprite_show(0);

	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		tilemap_scroll(0, scroll, 0);
		tilemap_scroll(1, (frames >> 1) % (8 * LOOP), 0);
		sprite_move(0, x, y);

		frames++;
		scroll = (scroll + 2) % (8 * LOOP);
		input_update();
		char	joy = joy_state(0) | joy_state(1);
		if (((joy & K2_JOY_LEFT) || key_down(K2_KEY_A) || key_down(K2_KEY_LEFT)) && x > 8)
			x -= 2;
		if (((joy & K2_JOY_RIGHT) || key_down(K2_KEY_D) || key_down(K2_KEY_RIGHT)) && x < 296)
			x += 2;
		if (((joy & K2_JOY_UP) || key_down(K2_KEY_W) || key_down(K2_KEY_UP)) && y > 8)
			y -= 2;
		if ((joy & K2_JOY_DOWN) || key_down(K2_KEY_S) || key_down(K2_KEY_DOWN))
			y += 2;

		// What is under the ship's nose and tail?
		int		row = (y + 13) / 8;
		if (tilemap_get(0, (scroll + x + 14) / 8, row) != SKY || tilemap_get(0, (scroll + x + 2) / 8, row) != SKY)
		{
			y -= 4;
			hits++;
		}
	}

	init_text();
	show_text();
	printf("\n\n\n\nFRAMES: %u  GROUND: %s\n", frames, hits ? "TOUCHED" : "CLEAR");
	return 0;
}
