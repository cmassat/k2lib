#include "k2_internal.h"

// ---- Bitmap graphics. Registers and geometry from Core2Test's gfx.asm, DMA
// from its dma_probe test: fills of any size are right, long copies are not.

#define DMA_REG		0xf01f00ul

#define PICTURE_SIZE	(1024ul + K2_BITMAP_BYTES)

__noinline void set_palette(char color, char r, char g, char b)
{
	far_t	at = VKY_CLUT0 + 4 * (unsigned)color;
	far_poke(at, b);
	far_poke(at + 1, g);
	far_poke(at + 2, r);
	far_poke(at + 3, 0);
	if (color == 0)                 // 0 is transparent: the background shows
	{
		far_poke(VKY_BACK, b);
		far_poke(VKY_BACK + 1, g);
		far_poke(VKY_BACK + 2, r);
	}
}

__noinline void show_bitmap(void)
{
	far_poke(VKY_BORDER, 0);
	far_poke(VKY_LAYERS, 0x54);     // front to back: maps 0 and 1, bitmap 0
	far_poke(VKY_LAYERS + 1, 0);
	far_poke(VKY_BITMAP0 + 1, (char)K2_BITMAP);
	far_poke(VKY_BITMAP0 + 2, (char)(K2_BITMAP >> 8));
	far_poke(VKY_BITMAP0 + 3, (char)(K2_BITMAP >> 16));
	far_poke(VKY_BITMAP0, 1);
	far_poke(VKY_MEMTEXT, 0);
	far_poke(VKY_CTRL1, far_peek(VKY_CTRL1) & 0x3e);    // 60 Hz, no memory text
	far_poke(VKY_CTRL0, 0x3c);      // graphics, bitmap, tiles, sprites
}

__noinline void show_text(void)
{
	far_poke(VKY_CTRL1, (far_peek(VKY_CTRL1) & 0xfe) | 0xc0);
	far_poke(VKY_CTRL0, 0x01);
	far_poke(VKY_MEMTEXT, 1);
}

__noinline void init_bitmap(void)
{
	static const char	names[10][3] = {
		{0, 0, 0}, {0, 255, 255}, {255, 128, 0}, {255, 255, 255}, {255, 0, 0},
		{0, 255, 0}, {255, 255, 0}, {0, 0, 255}, {128, 128, 128}, {8, 24, 48}
	};

	init_flat_mem();
	for (char i = 128; i > 0; i--)  // sprites left on by an earlier program
		sprite_hide(i - 1);
	tilemap_hide(0);
	tilemap_hide(1);
	far_poke(VKY_MAPS + 24, 0);     // the third map, not used here

	for (char i = 0; i < 10; i++)
		set_palette(i, names[i][0], names[i][1], names[i][2]);
	for (char i = 10; i < 16; i++)
		set_palette(i, 0, 0, 0);
	char	c = 16;
	for (char r = 0; r < 6; r++)
		for (char g = 0; g < 6; g++)
			for (char b = 0; b < 6; b++)
				set_palette(c++, r * 51, g * 51, b * 51);
	for (char i = 0; i < 24; i++)
	{
		char	v = 8 + 10 * i;
		set_palette(K2_GRAY(i), v, v, v);
	}

	bitmap_clear(0);
	show_bitmap();
}

static far_t bitmap_at(int x, int y)
{
	// 320 * y as 256 * y + 64 * y, much faster than a 32-bit multiply
	return K2_BITMAP + ((unsigned long)(unsigned)y << 8) + (((unsigned)y << 6) + (unsigned)x);
}

// The engine only runs during vertical blank, so this takes up to a frame.
static __noinline void dma_box(far_t at, unsigned w, unsigned h, char color)
{
	far_poke(DMA_REG, 0x07);        // enable, 2D, fill
	far_poke(DMA_REG + 1, color);
	far_poke(DMA_REG + 8, (char)at);
	far_poke(DMA_REG + 9, (char)(at >> 8));
	far_poke(DMA_REG + 10, (char)(at >> 16));
	far_poke(DMA_REG + 12, (char)w);
	far_poke(DMA_REG + 13, (char)(w >> 8));
	far_poke(DMA_REG + 14, (char)h);
	far_poke(DMA_REG + 15, (char)(h >> 8));
	far_poke(DMA_REG + 18, (char)320);
	far_poke(DMA_REG + 19, 320 >> 8);
	far_poke(DMA_REG, 0x87);        // start
	while (far_peek(DMA_REG + 1) & 0x80)
		;
	far_poke(DMA_REG, 0);
}

__noinline void bitmap_clear(char color)
{
	dma_box(K2_BITMAP, K2_WIDTH, K2_HEIGHT, color);
}

__noinline void bitmap_pixel(int x, int y, char color)
{
	if ((unsigned)x < K2_WIDTH && (unsigned)y < K2_HEIGHT)
		far_poke(bitmap_at(x, y), color);
}

__noinline char bitmap_get(int x, int y)
{
	if ((unsigned)x < K2_WIDTH && (unsigned)y < K2_HEIGHT)
		return far_peek(bitmap_at(x, y));
	return 0;
}

__noinline void bitmap_box(int x, int y, int w, int h, char color)
{
	if (x < 0)
	{
		w += x;
		x = 0;
	}
	if (y < 0)
	{
		h += y;
		y = 0;
	}
	if (w <= 0 || h <= 0 || x >= K2_WIDTH || y >= K2_HEIGHT)
		return;
	if (w > K2_WIDTH - x)
		w = K2_WIDTH - x;
	if (h > K2_HEIGHT - y)
		h = K2_HEIGHT - y;

	far_t	at = bitmap_at(x, y);
	if ((unsigned long)(unsigned)w * (unsigned)h >= 4000)   // worth waiting for DMA
		dma_box(at, w, h, color);
	else
		for (int i = 0; i < h; i++)
		{
			far_fill(at, color, w);
			at += K2_WIDTH;
		}
}

__noinline void bitmap_frame(int x, int y, int w, int h, char color)
{
	if (w <= 0 || h <= 0)
		return;
	bitmap_box(x, y, w, 1, color);
	bitmap_box(x, y + h - 1, w, 1, color);
	bitmap_box(x, y, 1, h, color);
	bitmap_box(x + w - 1, y, 1, h, color);
}

__noinline void bitmap_line(int x0, int y0, int x1, int y1, char color)
{
	int		dx = x1 - x0, dy = y1 - y0, sx = 1, sy = 1;
	if (dx < 0)
	{
		dx = -dx;
		sx = -1;
	}
	if (dy < 0)
	{
		dy = -dy;
		sy = -1;
	}
	int		err = dx - dy;
	for (;;)
	{
		bitmap_pixel(x0, y0, color);
		if (x0 == x1 && y0 == y1)
			break;
		int		e = 2 * err;
		if (e > -dy)
		{
			err -= dy;
			x0 += sx;
		}
		if (e < dx)
		{
			err += dx;
			y0 += sy;
		}
	}
}

__noinline bool load_picture(const char * name)
{
	if (!open_file(name))
		return false;
	bool	ok = false;
	if (file_size() != PICTURE_SIZE)
		k2_load_error = K2_FILE_NOT_PICTURE;
	else
	{
		char	first[4];               // B, G, R, 0
		if (read_file(first, 4) == 4)
		{
			set_palette(0, first[2], first[1], first[0]);
			ok = read_file_far(VKY_CLUT0 + 4, 1020) == 1020 &&
				read_file_far(K2_BITMAP, file_size() - 1024) == K2_BITMAP_BYTES;
		}
	}
	close_file();
	return ok;
}
