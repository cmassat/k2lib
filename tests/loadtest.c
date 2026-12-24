#include <k2.h>

static int failed;

static void check(const char * name, bool ok)
{
	if (!ok)
	{
		printf("BAD %s\n", name);
		failed++;
	}
}

int main(void)
{
	init_text();
	if (!init_sd())
		return 1;
	Bitmap beach = 0, forest = 0, tall = 0, raw = 0;
	check("missing", !bitmap_load(&beach, "missing.raw") && !beach && file_error() == K2_FILE_NOT_FOUND);
	check("null out", !bitmap_load(0, "beach.raw"));
	check("wrong size", !bitmap_load(&beach, "LOCKED.TXT") && !beach && file_error() == K2_FILE_NOT_PICTURE);
	far_t all = sram_alloc(0xf8000ul);
	check("no memory", all && !bitmap_load(&beach, "beach.raw") && !beach && file_error() == K2_FILE_NO_MEMORY);
	sram_free(all);

	if (!bitmap_load(&beach, "beach.raw"))
	{
		check("read error", !beach && file_error() == K2_FILE_READ_ERROR && sram_alloc(0xf8000ul));
		if (!failed)
			puts("Read error handled");
		return 0;
	}
	check("loaded", bitmap_load(&forest, "FOREST") && bitmap_load(&tall, "tall.dat"));
	check("bitmap_load", bitmap_load(&raw, "PIXELS.BMP") && bitmap_get_pixel(raw, 0, 0) == 'B');
	bitmap_free(raw);
	check("get beach", bitmap_get_pixel(beach, 0, 0) == K2_RED);
	check("set beach", bitmap_set_pixel(beach, 319, 199, K2_WHITE));
	check("get forest", bitmap_get_pixel(forest, 319, 199) == K2_GREEN);
	check("set y out", !bitmap_set_pixel(beach, 0, 200, K2_WHITE));
	check("set x neg", !bitmap_set_pixel(forest, -1, 0, K2_RED));
	check("set x out", !bitmap_set_pixel(forest, 320, 0, K2_RED));
	check("get y out", bitmap_get_pixel(beach, 0, 200) == 0);

	init_bitmap();
	check("display tall", bitmap_display(tall) && bitmap_get(319, 239) == K2_BLUE);
	check("display beach", bitmap_display(beach) && bitmap_get(0, 20) == K2_RED &&
		bitmap_get(319, 219) == K2_WHITE && !bitmap_get(0, 19) && !bitmap_get(319, 220));
	bitmap_free(beach);
	check("display forest", !bitmap_display(beach) && bitmap_display(forest) && bitmap_get(0, 20) == K2_GREEN);
	bitmap_free(forest);
	bitmap_free(tall);
	check("reject k2p", !bitmap_load(&beach, "TESTCARD.K2P") && !beach && file_error() == K2_FILE_NOT_PICTURE);
	check("reclaimed", sram_alloc(0xf8000ul) != 0);
	show_text();
	if (!failed)
		puts("LOADTEST PASSED");
	return 0;
}
