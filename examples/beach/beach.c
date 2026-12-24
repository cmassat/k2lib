// Two raw 320 x 200 images sharing the default palette.
#include <k2.h>

int main(void)
{
	init_text();
	if (!init_sd())
		return 1;

	Bitmap beach, forest;
	if (!bitmap_load(&beach, "BEACH.RAW"))
	{
		printf("BEACH.RAW error %d\n", file_error());
		return 1;
	}
	if (!bitmap_load(&forest, "FOREST"))
	{
		printf("FOREST error %d\n", file_error());
		bitmap_free(beach);
		return 1;
	}

	init_bitmap();
	bitmap_display(beach);
	for (int i = 0; i < 120; i++)
		wait_frame();
	bitmap_display(forest);
	for (int i = 0; i < 120; i++)
		wait_frame();

	bitmap_free(beach);
	bitmap_free(forest);
	show_text();
	puts("Both pictures displayed");
	return 0;
}
