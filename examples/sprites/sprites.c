// Fly the ship with a joystick, WASD or the arrow keys and pick up the coins.
// STOP (Esc) ends the demo. The ship flies for as long as a direction is held.
#include <k2.h>

static far_t ship_pixels, coin_pixels;

#define COINS	6
#define SHIP	0               // sprite numbers
#define COIN	1

static const char ship_art[] =
	"       ##       "
	"       ##       "
	"      ####      "
	"      #oo#      "
	"     ##oo##     "
	"     #oooo#     "
	"     #oooo#     "
	"    ########    "
	"   ##########   "
	"  ############  "
	" ##-########-## "
	"###-########-###"
	"##--###--###--##"
	"#   ##    ##   #"
	"    **    **    "
	"    **    **    ";

// The coin turning: face on, turned, edge on. Turned is used twice.
static const char coin_art[3][65] = {
	"  ****  "
	" *++++* "
	"*++**++*"
	"*+*+++**"
	"*+*+++**"
	"*++**++*"
	" *++++* "
	"  ****  ",

	"   **   "
	"  *++*  "
	"  *++*  "
	"  *++*  "
	"  *++*  "
	"  *++*  "
	"  *++*  "
	"   **   ",

	"   *    "
	"   *    "
	"   *    "
	"   *    "
	"   *    "
	"   *    "
	"   *    "
	"   *    "
};

static void make(far_t at, const char * art)
{
	for (int i = 0; art[i]; i++)
	{
		char	c = 0;
		switch (art[i])
		{
		case '#': c = K2_GRAY(18); break;
		case '-': c = K2_RED; break;
		case 'o': c = K2_CYAN; break;
		case '*': c = K2_ORANGE; break;
		case '+': c = K2_YELLOW; break;
		}
		far_poke(at + i, c);
	}
}

static unsigned	seed = 1234;

static int random(int below)
{
	seed ^= seed << 7;
	seed ^= seed >> 9;
	seed ^= seed << 8;
	return seed % (unsigned)below;
}

int main(void)
{
	ship_pixels = gfx_alloc(512);
	coin_pixels = gfx_alloc(192);
	if (!ship_pixels || !coin_pixels)
		return 1;
	int		cx[COINS], cy[COINS];
	int		x = 80, y = 112, coins = 0;

	init_input();
	init_bitmap();
	for (int i = 0; i < 150; i++)           // stars
		bitmap_pixel(random(320), random(240), K2_GRAY(random(24)));

	make(ship_pixels, ship_art);                // two copies: long and short flame
	make(ship_pixels + 256, ship_art);
	far_fill(ship_pixels + 256 + 15 * 16, 0, 16);
	for (char i = 0; i < 3; i++)
		make(coin_pixels + 64 * i, coin_art[i]);
	sprite_image(SHIP, ship_pixels, 16);
	sprite_move(SHIP, x, y);
	sprite_show(SHIP);
	for (char i = 0; i < COINS; i++)
	{
		cx[i] = 160 + 24 * i;
		cy[i] = 116;
		sprite_image(COIN + i, coin_pixels, 8);
		sprite_show(COIN + i);
	}

	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		input_update();
		char	joy = joy_state(0) | joy_state(1);
		if (((joy & K2_JOY_LEFT) || key_down(K2_KEY_A) || key_down(K2_KEY_LEFT)) && x > 8)
			x -= 2;
		if (((joy & K2_JOY_RIGHT) || key_down(K2_KEY_D) || key_down(K2_KEY_RIGHT)) && x < 296)
			x += 2;
		if (((joy & K2_JOY_UP) || key_down(K2_KEY_W) || key_down(K2_KEY_UP)) && y > 8)
			y -= 2;
		if (((joy & K2_JOY_DOWN) || key_down(K2_KEY_S) || key_down(K2_KEY_DOWN)) && y < 216)
			y += 2;
		sprite_move(SHIP, x, y);

		char	t = (char)frame_count();
		sprite_image(SHIP, ship_pixels + ((t & 4) ? 256 : 0), 16);
		char	turn = (t >> 3) & 3;            // 0 1 2 1
		if (turn == 3)
			turn = 1;

		for (char i = 0; i < COINS; i++)
		{
			sprite_image(COIN + i, coin_pixels + 64 * turn, 8);
			sprite_move(COIN + i, cx[i], cy[i]);
			if (sprites_touch(SHIP, COIN + i))
			{
				coins++;
				if (coins <= 36)                // one mark each along the top
					bitmap_box(8 + 8 * coins, 12, 6, 6, K2_YELLOW);
				cx[i] = 16 + random(280);
				cy[i] = 24 + random(190);
			}
		}
	}

	init_text();
	show_text();
	printf("\n\n\n\nCOINS: %d\n", coins);
	return 0;
}
