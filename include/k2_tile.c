#include "k2_internal.h"

// ---- Tile maps. The hardware shows map pixel (8, 0) at the top left of the
// bitmap, so it is told that the map starts one column earlier. Measured by
// tests/tiletest.c.

struct K2Map
{
	far_t	cells;
	int		w, h;
};

static K2Map k2_maps[2];

__noinline void tile_set(char set, far_t pixels)
{
	far_t	reg = VKY_SETS + 4 * (set & 7);
	far_poke(reg, (char)pixels);
	far_poke(reg + 1, (char)(pixels >> 8));
	far_poke(reg + 2, (char)(pixels >> 16));
	far_poke(reg + 3, 0);
}

__noinline void tilemap_hide(char map)
{
	far_poke(VKY_MAPS + 12 * (map & 1), 0);
}

__noinline void tilemap_scroll(char map, int x, int y)
{
	char	reg[4];
	reg[0] = (char)((x & 0x78) << 1) | (x & 7);
	reg[1] = (char)(x >> 7);
	reg[2] = (char)((y & 0x78) << 1) | (y & 7);
	reg[3] = (char)(y >> 7);
	far_write(VKY_MAPS + 12 * (map & 1) + 8, reg, 4);
}

__noinline void tilemap_show(char map, far_t cells, int w, int h)
{
	K2Map	*	m = k2_maps + (map & 1);
	m->cells = cells;
	m->w = w;
	m->h = h;

	far_t	start = cells - 2;
	char	reg[8];
	reg[0] = 0x11;                  // 8 x 8 tiles, enable
	reg[1] = (char)start;
	reg[2] = (char)(start >> 8);
	reg[3] = (char)(start >> 16);
	reg[4] = (char)w;
	reg[5] = 0;
	reg[6] = (char)h;
	reg[7] = 0;
	tilemap_scroll(map, 0, 0);
	far_write(VKY_MAPS + 12 * (map & 1), reg, 8);
}

static far_t tilemap_at(char map, int x, int y)
{
	K2Map	*	m = k2_maps + (map & 1);
	if ((unsigned)x >= (unsigned)m->w || (unsigned)y >= (unsigned)m->h)
		return 0;
	return m->cells + 2ul * ((unsigned)y * (unsigned)m->w + (unsigned)x);
}

__noinline void tilemap_put(char map, int x, int y, unsigned cell)
{
	far_t	at = tilemap_at(map, x, y);
	if (at)
		far_write(at, &cell, 2);
}

__noinline unsigned tilemap_get(char map, int x, int y)
{
	unsigned	cell = 0;
	far_t		at = tilemap_at(map, x, y);
	if (at)
		far_read(&cell, at, 2);
	return cell;
}

__noinline void tilemap_fill(char map, unsigned cell)
{
	K2Map	*	m = k2_maps + (map & 1);
	unsigned	row[64];
	for (char i = 0; i < 64; i++)
		row[i] = cell;
	unsigned	left = (unsigned)m->w * (unsigned)m->h;
	far_t		at = m->cells;
	while (left)
	{
		unsigned	n = left < 64 ? left : 64;
		far_write(at, row, 2 * n);
		at += 128;
		left -= n;
	}
}
