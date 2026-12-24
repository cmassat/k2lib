#include <k2.h>

static int failed;
static far_t blocks[32];

static void check(const char *name, bool ok)
{
	if (!ok)
	{
		printf("BAD %s\n", name);
		failed++;
	}
}

int main(void)
{
	far_t a = sram_alloc(1);
	far_poke(a, 42);
	init_text();
	check("automatic flat memory", a == 0x108000ul && far_peek(a) == 42);
	far_t image = gfx_alloc(1);
	far_t next = gfx_alloc(64);
	check("graphics alignment", image == K2_BITMAP + K2_BITMAP_BYTES && next == image + 64);
	check("graphics limits", !gfx_alloc(0xfffffffful) && !gfx_alloc(0xad400ul));
	sram_free(image);
	sram_free(next);
	image = gfx_alloc(0xad400ul);
	check("graphics exact fit", image == K2_BITMAP + K2_BITMAP_BYTES && !gfx_alloc(1));
	sram_free(image);
	check("size limits", !sram_alloc(0) && !sram_alloc(0xfffffffful));
	check("small block", !bitmap_save(a) && !bitmap_restore(a));
	sram_free(0);
	sram_free(a + 1);
	sram_free(a);
	sram_free(a);

	for (char i = 0; i < 32; i++)
	{
		blocks[i] = sram_alloc(3);
		check("small allocations", blocks[i] == a + 3 * i);
	}
	check("table full", !sram_alloc(1));
	sram_free(blocks[1]);
	sram_free(blocks[2]);
	check("merged gap", sram_alloc(6) == blocks[1]);
	check("after gap", sram_alloc(1) == a + 96);
	sram_free(a + 96);
	for (char i = 0; i < 32; i++)
		sram_free(blocks[i]);

	far_t all = sram_alloc(0xf8000ul);
	check("exact fit", all == a && !sram_alloc(1));
	sram_free(all);

	for (char i = 0; i < 16; i++)
	{
		blocks[i] = gfx_alloc(64);
		blocks[16 + i] = sram_alloc(64);
		check("interleaved", blocks[i] == K2_BITMAP + K2_BITMAP_BYTES + 64ul * i &&
			blocks[16 + i] == a + 64ul * i);
	}
	check("shared table full", !gfx_alloc(64) && !sram_alloc(64));
	sram_free(blocks[0]);
	check("gfx gap with sram live", gfx_alloc(64) == K2_BITMAP + K2_BITMAP_BYTES && !sram_alloc(64));
	for (char i = 0; i < 32; i++)
		sram_free(blocks[i]);

	init_bitmap();
	for (char i = 0; i < 13; i++)
	{
		blocks[i] = bitmap_alloc();
		check("bitmap allocation", blocks[i] == a + K2_BITMAP_BYTES * i);
	}
	check("no room", !bitmap_alloc());
	far_t b = blocks[12];
	bitmap_pixel(0, 0, K2_RED);
	bitmap_pixel(319, 239, K2_BLUE);
	check("save", bitmap_save(a));
	bitmap_clear(K2_GREEN);
	check("second save", bitmap_save(b));
	check("restore", bitmap_restore(a) && bitmap_get(0, 0) == K2_RED &&
		bitmap_get(319, 239) == K2_BLUE && bitmap_get(0, 150) == K2_BLACK);
	check("second restore", bitmap_restore(b) && bitmap_get(0, 0) == K2_GREEN &&
		bitmap_get(319, 239) == K2_GREEN);
	bitmap_free(a);
	check("invalid buffer", !bitmap_restore(a) && !bitmap_save(0) && !bitmap_save(b + 1));
	check("reuse", bitmap_alloc() == a);
	show_text();
	if (!failed)
		puts("SRAMTEST PASSED");
	return 0;
}
