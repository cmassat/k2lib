// Tile map test. Checks cells and registers, then shows three scroll positions
// for 3 seconds each: every green tile square must exactly cover a red bitmap
// square, so any red is an error. Yellow (map 0) must be in front of cyan
// (map 1), and the grey sprite in front of both.
#include <k2.h>
#include "addresses.h"

#define W	64
#define H	50

static int	failed;

static void check(const char * name, bool ok)
{
	printf("%s %s\n", ok ? "ok  " : "BAD ", name);
	if (!ok)
		failed++;
}

static void square(char map, int x, int y, char first)      // 2 x 2 tiles
{
	for (char i = 0; i < 4; i++)
		tilemap_put(map, x + (i & 1), y + (i >> 1), first + i);
}

static const char	spots[6][2] = {{4, 4}, {20, 9}, {37, 27}, {45, 35}, {60, 46}, {30, 20}};

static void scene(int sx, int sy)
{
	bitmap_clear(0);
	for (char i = 0; i < 6; i++)
	{
		int		x = 8 * spots[i][0] - sx, y = 8 * spots[i][1] - sy;
		bitmap_box(x - 1, y - 1, 18, 18, K2_WHITE);
		bitmap_box(x, y, 16, 16, K2_RED);
		bitmap_box(x + 2, y + 2, 12, 12, K2_BLUE);
	}
	tilemap_scroll(0, sx, sy);
	tilemap_scroll(1, sx, sy);
	for (int i = 0; i < 180; i++)
		wait_frame();
}

int main(void)
{
	init_text();
	text_goto(0, 4);
	init_bitmap();

	far_fill(K2_TILES, 0, 0x4000);              // tile 0 is empty
	far_fill(K2_TILES + 64, K2_GREEN, 256);     // 1-4: a hollow 16 x 16 square
	for (char t = 0; t < 4; t++)
		for (char y = 0; y < 6; y++)
			far_fill(K2_TILES + 64 * (t + 1) + 8 * (y + (t < 2 ? 2 : 0)) + (t & 1 ? 0 : 2), 0, 6);
	far_fill(K2_TILES + 64 * 5, K2_YELLOW, 256);
	far_fill(K2_TILES + 0x4000 + 64 * 255, K2_CYAN, 64);    // last tile of set 1
	tile_set(0, K2_TILES);
	tile_set(1, K2_TILES + 0x4000);

	far_t	map1 = K2_MAPS + 0xf000;            // crosses into $0B0000
	far_poke(map1 + 2ul * W * H, 0x77);
	far_poke(map1 - 1, 0x77);
	tilemap_show(0, K2_MAPS + 0x1000, W, H);
	tilemap_show(1, map1, W, H);
	tilemap_fill(0, 0);
	tilemap_fill(1, 0x1ff);
	check("fill", tilemap_get(1, 0, 0) == 0x1ff && tilemap_get(1, W - 1, H - 1) == 0x1ff &&
		far_peek(map1 + 2ul * W * H) == 0x77 && far_peek(map1 - 1) == 0x77);
	tilemap_fill(1, 0);
	tilemap_put(1, 5, 45, 0x102);
	check("put and get", tilemap_get(1, 5, 45) == 0x102 && far_peek(map1 + 2ul * (45 * W + 5)) == 2 &&
		tilemap_get(1, 4, 45) == 0 && tilemap_get(1, 6, 45) == 0);
	tilemap_put(1, 5, 45, 0);
	tilemap_put(1, W, 0, 7);
	tilemap_put(1, -1, 1, 7);
	tilemap_put(1, 0, H, 7);
	check("outside the map", tilemap_get(1, 0, 1) == 0 && tilemap_get(1, W - 1, 0) == 0 &&
		tilemap_get(1, W, 0) == 0 && far_peek(map1 + 2ul * W * H) == 0x77);

	tilemap_scroll(1, 192, 163);
	char	r[12];
	far_read(r, 0xf0120cul, 12);
	bool	readable = false;                   // on a K2 every byte reads the same
	for (char i = 1; i < 12; i++)
		if (r[i] != r[0])
			readable = true;
	if (readable)
		check("scroll", r[8] == 0x80 && r[9] == 1 && r[10] == 0x43 && r[11] == 1);
	else
		puts("--   scroll registers cannot be read here");

	for (char i = 0; i < 6; i++)
		square(0, spots[i][0], spots[i][1], 1);
	square(0, 28, 25, 5);                       // 2 x 2 yellow over 3 x 1 cyan
	for (char i = 0; i < 4; i++)
		tilemap_put(1, 27 + i, 26, 0x1ff);
	tilemap_put(0, 0, 0, 5);                    // the corners of the map
	tilemap_put(0, W - 1, H - 1, 5);

	far_fill(K2_SPRITES, K2_GRAY(12), 64);
	sprite_image(0, K2_SPRITES, 8);
	sprite_show(0);

	sprite_move(0, 8 * 29, 8 * 26);
	scene(0, 0);
	sprite_move(0, 8 * 29 - 101, 8 * 26 - 67);
	scene(101, 67);
	sprite_move(0, 8 * 29 - 192, 8 * 26 - 160);
	scene(192, 160);                            // as far as this map goes

	show_text();
	if (failed)
		printf("TILETEST FAILED: %d\n", failed);
	else
		puts("TILETEST PASSED");
	return 0;
}
