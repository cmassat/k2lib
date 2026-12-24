// Sprite test. Checks the registers, then shows a picture for 6 seconds: each
// green sprite must exactly cover a red square, so any red is an error. The
// blue middle is the bitmap showing through. The lower row is sprites 64 to 67.
// Of the solid squares yellow is in front, then cyan, then orange.
// The four letters F: plain, mirrored left to right, upside down, and both.
#include <k2.h>
#include "addresses.h"

static int	failed;

static void check(const char * name, bool ok)
{
	printf("%s %s\n", ok ? "ok  " : "BAD ", name);
	if (!ok)
		failed++;
}

// Sprites 64-127 have the same addresses as 0-63: bit 6 of $0001 picks them.
static void far_regs(char n, char * r)
{
	volatile char *	io = (volatile char *)0x0001;
	if (n & 64)
		*io |= 0x40;
	far_read(r, 0xf01900ul + 8 * (unsigned)(n & 63), 8);
	*io &= 0xbf;
}

static bool regs(char n, char ctrl, far_t at, int x, int y)
{
	char	r[8];
	far_regs(n, r);
	return r[0] == ctrl && r[1] == (char)at && r[2] == (char)(at >> 8) && r[3] == (char)(at >> 16) &&
		(r[4] | (r[5] << 8)) == x + 32 && (r[6] | (r[7] << 8)) == y + 32;
}

static bool off(char n)
{
	char	r[8];
	far_regs(n, r);
	return r[0] == 0;
}

int main(void)
{
	static const int	xs[4] = {40, 80, 140, 210};
	far_t	at[4], p = K2_SPRITES + 0xff00;     // the 24 and 32 cross into $070000

	init_text();
	text_goto(0, 4);
	init_bitmap();

	bool	ok = true;
	for (char i = 0; i < 128; i++)
		ok = ok && off(i);
	check("all off at the start", ok);

	for (char i = 0; i < 4; i++)
	{
		char	size = 8 * (i + 1);
		at[i] = p;
		far_fill(p, K2_GREEN, (unsigned)size * size);
		for (char y = 2; y < size - 2; y++)
			far_fill(p + (unsigned)y * size + 2, 0, size - 4);
		p += (unsigned)size * size;

		for (char row = 0; row < 2; row++)
		{
			int		x = xs[i] + row, y = 40 + 80 * row + i;     // odd and even places
			char	n = i + 64 * row;
			bitmap_frame(x - 1, y - 1, size + 2, size + 2, K2_WHITE);
			bitmap_box(x, y, size, size, K2_RED);
			bitmap_box(x + 2, y + 2, size - 4, size - 4, K2_BLUE);
			sprite_image(n, at[i], size);
			sprite_move(n, x, y);
			sprite_show(n);
		}
	}
	check("size 8", regs(0, 0x61, at[0], 40, 40));
	check("size 16", regs(1, 0x41, at[1], 80, 41));
	check("size 24", regs(2, 0x21, at[2], 140, 42));
	check("size 32", regs(67, 0x01, at[3], 211, 123));

	// Solid squares, 10 overlapping 11: which number is in front?
	far_fill(K2_SPRITES, K2_YELLOW, 1024);
	far_fill(K2_SPRITES + 1024, K2_CYAN, 1024);
	sprite_image(10, K2_SPRITES, 32);
	sprite_image(11, K2_SPRITES + 1024, 32);
	sprite_show(10);
	sprite_show(11);

	sprite_move(10, 100, 100);
	sprite_move(11, 131, 131);
	check("corners touch", sprites_touch(10, 11) && sprites_touch(11, 10));
	sprite_move(11, 132, 100);
	check("side by side", !sprites_touch(10, 11));
	sprite_move(11, 100, 68);
	check("one above", !sprites_touch(10, 11));
	sprite_move(11, 90, 90);
	sprite_hide(11);
	check("hidden", off(11) && !sprites_touch(10, 11));
	sprite_show(11);
	check("shown again", regs(11, 0x01, K2_SPRITES + 1024, 90, 90) && sprites_touch(10, 11));

	sprite_move(11, 320, 0);
	ok = off(11);
	sprite_move(11, 0, 240);
	ok = ok && off(11);
	sprite_move(11, -32, 0);
	ok = ok && off(11);
	sprite_move(11, 0, -500);
	check("off the screen", ok && off(11));
	sprite_move(11, 319, 239);
	ok = regs(11, 0x01, K2_SPRITES + 1024, 319, 239);
	sprite_move(11, -31, -31);
	check("partly off", ok && regs(11, 0x01, K2_SPRITES + 1024, -31, -31));

	sprite_image(63, K2_SPRITES, 8);
	sprite_show(63);
	check("never moved", regs(63, 0x61, K2_SPRITES, 0, 0) && sprites_touch(63, 11));
	sprite_hide(63);

	sprites_batch(true);
	sprite_move(10, 50, 60);
	sprite_hide(11);
	sprite_image(62, K2_SPRITES, 16);
	sprite_move(62, 200, 100);
	sprite_show(62);
	check("batched", regs(10, 0x01, K2_SPRITES, 100, 100) && !off(11) && off(62) &&
		!sprites_touch(10, 11));
	sprites_flush();
	check("flushed", regs(10, 0x01, K2_SPRITES, 50, 60) && off(11) && off(12) && off(63) &&
		regs(62, 0x41, K2_SPRITES, 200, 100) && regs(67, 0x01, at[3], 211, 123));
	sprite_image(127, K2_SPRITES, 32);
	sprite_move(127, 10, 20);
	sprite_show(127);
	sprite_move(62, 201, 100);
	check("128 held", off(127));
	sprites_flush();
	check("both halves flushed", regs(127, 0x01, K2_SPRITES, 10, 20) &&
		regs(62, 0x41, K2_SPRITES, 201, 100) && off(63) && off(126) && regs(66, 0x21, at[2], 141, 122));
	sprite_hide(127);
	sprites_flush();
	check("127 hidden, 63 kept", off(127) && off(63) && regs(0, 0x61, at[0], 40, 40));
	check("halves switched back", !(*(volatile char *)0x0001 & 0x40));

	sprite_hide(62);
	far_poke(0xf01900ul + 8, 0x40);             // a flush leaves the other sprites alone
	sprites_flush();
	check("only what changed", off(62) && far_peek(0xf01900ul + 8) == 0x40);
	far_poke(0xf01900ul + 8, 0x41);
	sprites_flush();
	sprite_show(11);
	sprites_batch(false);
	check("batch off flushes", !off(11));

	sprite_move(10, 60, 180);
	sprite_move(11, 76, 196);
	far_fill(K2_SPRITES + 2048, K2_ORANGE, 1024);   // 100 must be behind 11
	sprite_image(100, K2_SPRITES + 2048, 32);
	sprite_move(100, 92, 180);
	sprite_show(100);
	// The letter F four times: plain, left to right, top to bottom, both
	far_fill(K2_SPRITES + 3072, 0, 576);
	for (char y = 2; y < 22; y++)
		far_fill(K2_SPRITES + 3072 + 24 * (unsigned)y + 4, K2_WHITE, y < 6 ? 16 : y >= 10 && y < 14 ? 12 : 4);
	for (char i = 0; i < 4; i++)
	{
		sprite_flip(110 + i, i & 1, i & 2);     // before or after moving is the same
		sprite_image(110 + i, K2_SPRITES + 3072, 24);
		sprite_move(110 + i, 136 + 32 * i, 184);
		sprite_show(110 + i);
	}
	check("flipped", regs(111, 0x21, K2_SPRITES + 3072, 168 - 32768, 184) &&
		regs(112, 0x21, K2_SPRITES + 3072, 200, 184 - 32768));
	sprite_move(113, -10, -3);
	check("flipped, partly off", regs(113, 0x21, K2_SPRITES + 3072, 32768u - 10, 32768u - 3));
	sprite_move(113, -24, 0);
	ok = off(113);
	sprite_move(113, 0, 240);
	check("flipped, off the screen", ok && off(113));
	sprite_move(113, 200, 190);
	check("flipped, touching", sprites_touch(113, 112) && sprites_touch(112, 113) && !sprites_touch(113, 111));
	sprite_flip(113, false, false);
	check("not flipped any more", regs(113, 0x21, K2_SPRITES + 3072, 200, 190));
	sprite_flip(113, true, true);
	sprite_move(113, 232, 184);
	bitmap_frame(272, 176, 48, 40, K2_WHITE);
	sprite_image(12, K2_SPRITES, 32);           // sticks out of the right edge
	sprite_move(12, 304, 180);
	sprite_show(12);
	for (int i = 0; i < 360; i++)
		wait_frame();

	show_text();
	if (failed)
		printf("SPRITETEST FAILED: %d\n", failed);
	else
		puts("SPRITETEST PASSED");
	return 0;
}
