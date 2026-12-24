// SCREENS.RAW contains two 320 x 200 images, one byte per pixel,
// top row first, using the default k2lib palette. No headers or padding.
#include <k2.h>

#define IMAGE_BYTES (320ul * 200)
#define BORDER      (320 * 20)

static bool read_image(far_t buffer)
{
	// Center the image on k2lib's 320 x 240 screen.
	far_fill(buffer, K2_BLACK, BORDER);
	far_fill(buffer + BORDER + IMAGE_BYTES, K2_BLACK, BORDER);
	return read_file_far(buffer + BORDER, IMAGE_BYTES) == IMAGE_BYTES;
}

static bool load_pair(far_t first, far_t second)
{
	if (!open_file("SCREENS.RAW"))
		return false;
	bool ok = file_size() == 2 * IMAGE_BYTES &&
		read_image(first) && read_image(second);
	close_file();
	return ok;
}

int main(void)
{
	init_text();
	far_t first = bitmap_alloc();
	far_t second = bitmap_alloc();
	bool ok = first && second && init_sd() && load_pair(first, second);
	if (ok)
	{
		init_bitmap();
		bitmap_restore(first);
		for (int i = 0; i < 120; i++)
			wait_frame();
		bitmap_restore(second);
		for (int i = 0; i < 120; i++)
			wait_frame();
		show_text();
		puts("Both images displayed");
	}
	else
		puts("Check SRAM, SD card and SCREENS.RAW (128000 bytes)");

	bitmap_free(second);
	bitmap_free(first);
	return ok ? 0 : 1;
}
