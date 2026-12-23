#include "k2_internal.h"

// ---- Sprites. The hardware's (0,0) is 32 pixels up and left of the bitmap's,
// for every size: measured by tests/spritetest.c. Core2Test's 24 is against tiles.

struct K2Sprite                     // as in the hardware
{
	char		ctrl, addr[3];
	unsigned	x, y;               // 32 more than in the bitmap; bit 15: mirrored
};

#define FLIP		0x8000

static K2Sprite	k2_sprites[128];     // what VICKY has, or gets at the next flush
static char		k2_ctrl[128];        // ctrl while on the screen; 0: no image yet
static char		k2_size[128];
static bool		k2_shown[128];
static bool		k2_placed, k2_batch;
static char		k2_first = 128, k2_last;     // changed since the last flush

// A sprite that was never moved is at 0, 0.
static __noinline void sprite_setup(void)
{
	for (char i = 0; i < 128; i++)
		k2_sprites[i].x = k2_sprites[i].y = 32;
	k2_placed = true;
}

// VICKY shows 64 sprites at a time at the same address; this bit picks 64-127.
// It is off except in sprites_write: init_bitmap() starts with sprite 127.
#define IO_CTRL		(*(volatile char *)0x0001)
#define SPRITES_HIGH	0x40

// Both in the same half
static __noinline void sprites_write(char from, char to)
{
	char	high = from & 64;
	if (high)
		IO_CTRL |= SPRITES_HIGH;
	far_write(VKY_SPRITES + 8 * (unsigned)(from & 63), k2_sprites + from,
		8 * (unsigned)(char)(to - from + 1));
	if (high)
		IO_CTRL &= (char)~SPRITES_HIGH;
}

static __noinline void sprite_update(char n)
{
	K2Sprite	*	s = k2_sprites + n;
	char			edge = 32 - k2_size[n];
	unsigned		x = s->x & ~FLIP, y = s->y & ~FLIP;

	// Unsigned, so anything far up or left is also too big.
	char	ctrl = 0;
	if (k2_shown[n] && x < K2_WIDTH + 32 && y < K2_HEIGHT + 32 && x > edge && y > edge)
		ctrl = k2_ctrl[n];
	s->ctrl = ctrl;

	if (k2_batch)
	{
		if (n < k2_first)
			k2_first = n;
		if (n > k2_last)
			k2_last = n;
	}
	else if (n < 64)                // sprites_write can do this too, but slower
		far_write(VKY_SPRITES + 8 * (unsigned)n, s, 8);
	else
		sprites_write(n, n);
}

__noinline void sprites_flush(void)
{
	if (k2_first < 64 && k2_last >= 64)
	{
		sprites_write(k2_first, 63);
		k2_first = 64;
	}
	if (k2_first <= k2_last)
		sprites_write(k2_first, k2_last);
	k2_first = 128;
	k2_last = 0;
}

__noinline void sprites_batch(bool on)
{
	sprites_flush();
	k2_batch = on;
}

__noinline void sprite_image(char n, far_t pixels, char size)
{
	n &= 127;
	K2Sprite	*	s = k2_sprites + n;
	if (!k2_placed)
		sprite_setup();
	k2_ctrl[n] = (char)((32 - size) << 2) | 1;  // 32, 24, 16, 8 are 0 to 3 in bits 5-6
	k2_size[n] = size;
	s->addr[0] = (char)pixels;
	s->addr[1] = (char)(pixels >> 8);
	s->addr[2] = (char)(pixels >> 16);
	sprite_update(n);
}

__noinline void sprite_move(char n, int x, int y)
{
	n &= 127;
	K2Sprite	*	s = k2_sprites + n;
	if (!k2_placed)
		sprite_setup();
	s->x = (s->x & FLIP) | ((unsigned)(x + 32) & ~FLIP);
	s->y = (s->y & FLIP) | ((unsigned)(y + 32) & ~FLIP);
	sprite_update(n);
}

__noinline void sprite_flip(char n, bool across, bool down)
{
	n &= 127;
	K2Sprite	*	s = k2_sprites + n;
	if (!k2_placed)
		sprite_setup();
	s->x = (s->x & ~FLIP) | (across ? FLIP : 0);
	s->y = (s->y & ~FLIP) | (down ? FLIP : 0);
	sprite_update(n);
}

__noinline void sprite_show(char n)
{
	n &= 127;
	k2_shown[n] = true;
	sprite_update(n);
}

__noinline void sprite_hide(char n)
{
	n &= 127;
	k2_shown[n] = false;
	sprite_update(n);
}

__noinline bool sprites_touch(char a, char b)
{
	a &= 127;
	b &= 127;
	if (!k2_shown[a] || !k2_shown[b] || !k2_ctrl[a] || !k2_ctrl[b])
		return false;
	// a is less than its own size before b, and less than b's size after it
	unsigned	before = k2_size[a] - 1, both = before + k2_size[b];
	return ((k2_sprites[a].x - k2_sprites[b].x + before) & ~FLIP) < both &&
		((k2_sprites[a].y - k2_sprites[b].y + before) & ~FLIP) < both;
}
