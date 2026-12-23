// A piano for the mouse. Hold the left button on a key to play, and slide along the
// keys. The slider sets the volume. STOP ends it.
#include <k2.h>

#define KEYS_X	20
#define KEYS_Y	110
#define WHITE_W	20
#define WHITE_H	100
#define BLACK_W	12
#define BLACK_H	60
#define WHITES	14              // two octaves from middle C

#define SLIDE_X	80
#define SLIDE_Y	50
#define SLIDE_W	150             // 10 pixels for each step of the volume

#define NO_KEY	0xff

static const unsigned hz[24] = {
	262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,
	523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988
};
static const char white_note[7] = {0, 2, 4, 5, 7, 9, 11};

static bool has_black(char white)       // a black key between this one and the next?
{
	char	k = white % 7;
	return k != 2 && k != 6 && white < WHITES - 1;
}

static char note_of(char white)
{
	return white / 7 * 12 + white_note[white % 7];
}

static bool inside(int x, int y, int w, int h)
{
	int	mx = mouse_x(), my = mouse_y();
	return mx >= x && mx < x + w && my >= y && my < y + h;
}

static int black_x(char white)
{
	return KEYS_X + WHITE_W * (white + 1) - BLACK_W / 2;
}

static char key_under_pointer(void)
{
	for (char i = 0; i < WHITES; i++)   // the black ones lie on top
		if (has_black(i) && inside(black_x(i), KEYS_Y, BLACK_W, BLACK_H))
			return note_of(i) + 1;
	for (char i = 0; i < WHITES; i++)
		if (inside(KEYS_X + WHITE_W * i, KEYS_Y, WHITE_W, WHITE_H))
			return note_of(i);
	return NO_KEY;
}

static void draw_black(char white, char held)
{
	if (has_black(white))
		bitmap_box(black_x(white), KEYS_Y, BLACK_W, BLACK_H,
			note_of(white) + 1 == held ? K2_ORANGE : K2_GRAY(3));
}

// Only the keys that changed, so that nothing flickers.
static void draw_key(char note, char held)
{
	for (char i = 0; i < WHITES; i++)
	{
		if (note_of(i) == note)
		{
			bitmap_box(KEYS_X + WHITE_W * i + 1, KEYS_Y, WHITE_W - 2, WHITE_H,
				note == held ? K2_ORANGE : K2_WHITE);
			if (i)
				draw_black(i - 1, held);
			draw_black(i, held);
		}
		else if (note_of(i) + 1 == note)
			draw_black(i, held);
	}
}

static void draw_slider(char volume)
{
	int	x = SLIDE_X + 10 * volume;
	bitmap_box(SLIDE_X - 6, SLIDE_Y - 10, SLIDE_W + 12, 21, K2_BLACK);
	bitmap_box(SLIDE_X, SLIDE_Y - 2, SLIDE_W, 5, K2_GRAY(8));
	bitmap_box(SLIDE_X, SLIDE_Y - 2, 10 * volume, 5, K2_GREEN);
	bitmap_box(x - 5, SLIDE_Y - 10, 10, 21, K2_YELLOW);
}

int main(void)
{
	init_bitmap();
	init_input();
	init_psg();

	char	held = NO_KEY, volume = 10;
	bool	sliding = false;
	for (char n = 0; n < 24; n++)
		draw_key(n, held);
	draw_slider(volume);
	mouse_show(true);

	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		input_update();

		if (mouse_clicked(K2_MOUSE_LEFT) && inside(SLIDE_X - 6, SLIDE_Y - 10, SLIDE_W + 12, 21))
			sliding = true;
		if (!mouse_down(K2_MOUSE_LEFT))
			sliding = false;

		char	now = held, loud = volume;
		if (sliding)                    // follows the mouse, even beside the slider
		{
			int	v = (mouse_x() - SLIDE_X + 5) / 10;
			loud = mouse_x() < SLIDE_X ? 0 : v > 15 ? 15 : v;
		}
		// A click shorter than a frame still plays.
		if (!sliding && (mouse_down(K2_MOUSE_LEFT) || mouse_clicked(K2_MOUSE_LEFT)))
			now = key_under_pointer();
		else
			now = NO_KEY;

		if (now != held)
		{
			char	old = held;
			held = now;
			if (now == NO_KEY)
				psg_tone(0, 440, 0);
			else
				psg_tone(0, hz[now], volume);
			if (old != NO_KEY)
				draw_key(old, held);
			if (now != NO_KEY)
				draw_key(now, held);
		}
		if (loud != volume)
		{
			volume = loud;
			draw_slider(volume);
		}
	}
	psg_tone(0, 440, 0);
	mouse_show(false);
	init_text();
	show_text();
	puts("THAT WAS THE PIANO.");
	return 0;
}
