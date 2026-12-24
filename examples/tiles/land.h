// The landscape and ship shared by examples/tiles and examples/game.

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

static far_t tile_pixels, front_cells, back_cells;

static bool alloc_land(void)
{
	tile_pixels = gfx_alloc(6 * 64);
	front_cells = gfx_alloc(2ul * W * H + 2);
	back_cells = gfx_alloc(2ul * W * H + 2);
	return tile_pixels && front_cells && back_cells;
}

static void make_tiles(void)
{
	far_fill(tile_pixels, 0, 64);
	for (char y = 0; y < 8; y++)
		for (char x = 0; x < 8; x++)
		{
			char	at = 8 * y + x;
			char	speck = (x * 5 + y * 3) & 7;
			char	earth = speck == 0 ? K2_RGB(1, 1, 0) : K2_RGB(2, 1, 0);
			char	rock = speck == 1 ? K2_RGB(1, 1, 3) : K2_RGB(1, 1, 2);
			far_poke(tile_pixels + 64 * GRASS + at, y < 3 ? K2_RGB(0, 4 - (x & 1), 0) : earth);
			far_poke(tile_pixels + 64 * EARTH + at, earth);
			far_poke(tile_pixels + 64 * ROCK + at, rock);
			far_poke(tile_pixels + 64 * SLOPE_UP + at, x + y >= 7 ? rock : 0);
			far_poke(tile_pixels + 64 * SLOPE_DOWN + at, y >= x ? rock : 0);
		}
	tile_set(0, tile_pixels);
}

static void make_maps(void)
{
	far_fill(front_cells, 0, 2);
	far_fill(back_cells, 0, 2);
	tilemap_show(0, front_cells + 2, W, H);
	tilemap_show(1, back_cells + 2, W, H);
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

static void make_sky(void)              // dark at the top
{
	for (char i = 0; i < 24; i++)
		bitmap_box(0, 10 * i, 320, 10, K2_RGB(i / 8, i / 8, 2 + i / 8));
}

// Copy a picture drawn with characters to flat RAM, one byte per pixel.
static void make_sprite(far_t at, const char * art)
{
	for (int i = 0; art[i]; i++)
	{
		char	c = 0;
		switch (art[i])
		{
		case '#': c = K2_GRAY(20); break;
		case '-': c = K2_RED; break;
		case 'o': c = K2_CYAN; break;
		case '*': c = K2_ORANGE; break;
		case '+': c = K2_YELLOW; break;
		}
		far_poke(at + i, c);
	}
}
