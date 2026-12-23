// Bitmap self test: draws, reads the pixels back, prints the result as text.
#include <k2.h>

static int	failed;

static void check(const char * name, bool ok)
{
	printf("%s %s\n", ok ? "ok  " : "BAD ", name);
	if (!ok)
		failed++;
}

// Is a rectangle one colour, with none of it just outside?
static bool only(int x, int y, int w, int h, char c)
{
	for (int j = y; j < y + h; j += (h > 9 ? h - 1 : 1))
		for (int i = x; i < x + w; i++)
			if (bitmap_get(i, j) != c)
				return false;
	for (int i = x - 1; i <= x + w; i++)
		if (bitmap_get(i, y - 1) == c || bitmap_get(i, y + h) == c)
			return false;
	for (int j = y; j < y + h; j++)
		if (bitmap_get(x - 1, j) == c || bitmap_get(x + w, j) == c)
			return false;
	return true;
}

int main(void)
{
	init_text();
	text_goto(0, 4);
	far_poke(K2_BITMAP + 76800ul, 0x77);
	init_bitmap();

	bool	ok = true;
	for (unsigned long i = 0; i < 76800ul; i += 61)
		ok = ok && far_peek(K2_BITMAP + i) == 0;
	check("clear", ok && bitmap_get(319, 239) == 0 && far_peek(K2_BITMAP + 76800ul) == 0x77);

	bitmap_pixel(0, 0, 1); bitmap_pixel(319, 239, 2); bitmap_pixel(17, 205, 3);
	check("pixels", far_peek(K2_BITMAP) == 1 && far_peek(K2_BITMAP + 76799ul) == 2 &&
		far_peek(K2_BITMAP + 205ul * 320 + 17) == 3);
	bitmap_pixel(-1, 5, 9); bitmap_pixel(320, 5, 9); bitmap_pixel(5, -1, 9); bitmap_pixel(5, 240, 9);
	check("pixels off screen", bitmap_get(319, 4) == 0 && bitmap_get(0, 6) == 0 &&
		far_peek(K2_BITMAP + 76805ul) != 9 && far_peek(K2_BITMAP - 315ul) != 9);

	bitmap_box(20, 20, 30, 10, 4);
	check("small box", only(20, 20, 30, 10, 4));
	bitmap_box(60, 180, 200, 40, 5);        // DMA, across the $050000 bank
	check("large box", only(60, 180, 200, 40, 5));
	bitmap_box(-10, 100, 20, 5, 6);
	check("box off the left", bitmap_get(9, 104) == 6 && bitmap_get(10, 104) == 0 && bitmap_get(319, 99) == 0);
	bitmap_box(300, 230, 100, 100, 7);
	check("box off the corner", bitmap_get(300, 230) == 7 && bitmap_get(319, 239) == 7 &&
		bitmap_get(0, 231) == 0 && far_peek(K2_BITMAP + 76800ul) == 0x77);
	bitmap_box(400, 0, 5, 5, 9); bitmap_box(0, -9, 5, 5, 9); bitmap_box(5, 5, 0, 5, 9);
	check("boxes off screen", bitmap_get(80, 1) == 0 && bitmap_get(5, 5) == 0);

	bitmap_frame(100, 40, 50, 30, 8);
	check("frame", bitmap_get(100, 40) == 8 && bitmap_get(149, 69) == 8 && bitmap_get(149, 40) == 8 &&
		bitmap_get(101, 41) == 0 && bitmap_get(150, 69) == 0);

	bitmap_line(200, 20, 230, 50, 10);
	bitmap_line(230, 60, 200, 60, 11);
	bitmap_line(240, 100, 250, 20, 12);
	int		steep = 0;
	for (int y = 20; y <= 100; y++)
		for (int x = 240; x <= 250; x++)
			if (bitmap_get(x, y) == 12)
				steep++;
	check("lines", bitmap_get(200, 20) == 10 && bitmap_get(215, 35) == 10 && bitmap_get(230, 50) == 10 &&
		bitmap_get(200, 60) == 11 && bitmap_get(230, 60) == 11 && steep == 81);
	bitmap_line(-20, 150, 20, 150, 13);
	check("line off screen", bitmap_get(0, 150) == 13 && bitmap_get(20, 150) == 13 && bitmap_get(319, 149) == 0);

	unsigned	f = frame_count();
	for (char i = 0; i < 20; i++)
		bitmap_clear(i);
	unsigned	clears = frame_count() - f;
	f = frame_count();
	for (char i = 0; i < 20; i++)
		bitmap_line(0, i * 10, 319, 239 - i * 10, i);
	printf("20 clears: %u frames, 20 lines: %u frames\n", clears, frame_count() - f);

	show_text();
	if (failed)
		printf("GFXTEST FAILED: %d\n", failed);
	else
		puts("GFXTEST PASSED");
	return 0;
}
