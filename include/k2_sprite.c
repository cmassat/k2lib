#include "k2_internal.h"

// ---- Sprites. The hardware's (0,0) is 32 pixels up and left of the bitmap's,
// for every size: measured by tests/spritetest.c. Core2Test's 24 is against tiles.

struct K2Sprite
{
	char	ctrl, addr[3];          // as in the hardware
	int		x, y;
	char	size;
	bool	shown;
};

static K2Sprite k2_sprites[64];

static __noinline void sprite_update(char n)
{
	K2Sprite	*	s = k2_sprites + (n & 63);
	int				size = s->size;
	char			reg[8];

	bool	on = s->shown && s->x > -size && s->y > -size &&
		s->x < K2_WIDTH && s->y < K2_HEIGHT;
	unsigned	x = s->x + 32, y = s->y + 32;
	reg[0] = on ? s->ctrl : 0;
	reg[1] = s->addr[0];
	reg[2] = s->addr[1];
	reg[3] = s->addr[2];
	reg[4] = (char)x;
	reg[5] = (char)(x >> 8);
	reg[6] = (char)y;
	reg[7] = (char)(y >> 8);
	if (on)
		far_write(VKY_SPRITES + 8 * (unsigned)(n & 63), reg, 8);
	else
		far_poke(VKY_SPRITES + 8 * (unsigned)(n & 63), 0);
}

__noinline void sprite_image(char n, far_t pixels, char size)
{
	K2Sprite	*	s = k2_sprites + (n & 63);
	s->ctrl = (char)((32 - size) << 2) | 1;     // 32, 24, 16, 8 are 0 to 3 in bits 5-6
	s->addr[0] = (char)pixels;
	s->addr[1] = (char)(pixels >> 8);
	s->addr[2] = (char)(pixels >> 16);
	s->size = size;
	sprite_update(n);
}

__noinline void sprite_move(char n, int x, int y)
{
	K2Sprite	*	s = k2_sprites + (n & 63);
	s->x = x;
	s->y = y;
	sprite_update(n);
}

__noinline void sprite_show(char n)
{
	k2_sprites[n & 63].shown = true;
	sprite_update(n);
}

__noinline void sprite_hide(char n)
{
	k2_sprites[n & 63].shown = false;
	sprite_update(n);
}

__noinline bool sprites_touch(char a, char b)
{
	K2Sprite	*	s = k2_sprites + (a & 63), * t = k2_sprites + (b & 63);
	return s->shown && t->shown &&
		s->x < t->x + t->size && t->x < s->x + s->size &&
		s->y < t->y + t->size && t->y < s->y + s->size;
}
