// A checkerboard, a red box for a second, then the original board again.
#include <k2.h>

int main(void)
{
	init_text();
	far_t background = bitmap_alloc();
	if (!background)
	{
		puts("No room for a bitmap");
		return 1;
	}

	init_bitmap();
	for (int y = 0; y < 240; y += 20)
		for (int x = 0; x < 320; x += 20)
			if ((x + y) % 40)
				bitmap_box(x, y, 20, 20, K2_CYAN);

	bitmap_save(background);
	bitmap_box(60, 50, 200, 140, K2_RED);
	for (char i = 0; i < 60; i++)
		wait_frame();

	bitmap_restore(background);
	bitmap_free(background);
	init_input();
	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		input_update();
	}
	show_text();
	puts("Background restored");
	return 0;
}
