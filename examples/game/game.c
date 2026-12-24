// Coin Run: collect coins until the song ends. A red mine costs one coin. Uses
// tile maps, sprites, bitmap, input, PSG sound effects and MP3 music from the SD
// card together.
// Fly with a joystick (either port), WASD or the arrow keys. STOP (Esc) leaves.
//
// Put any MP3 on the card as K2TEST.MP3. Without one, a round is 60 seconds.
#include <k2.h>

#include "../tiles/land.h"

static far_t ship_pixels, mine_pixels, coin_pixels;

#define SONG	"K2TEST.MP3"
#define THINGS	8               // sprites 1 to 8
#define MINES	3               // the first ones are mines

static const char mine_art[] =
	"-  --  -"
	" ------ "
	" -####- "
	"--#--#--"
	"--#--#--"
	" -####- "
	" ------ "
	"-  --  -";

static const char coin_art[2][65] = {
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
	"   **   "
};

static const char digits[10][5] = {     // 3 x 5 dots
	{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
	{7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}
};

static const K2Note coin_sound[] = {
	{988, 12, 4}, {1319, 12, 6}, {1319, 9, 6}, {1319, 6, 6}, {1319, 3, 6}, {0, 0, 0}
};

static const K2Note mine_sound[] = {    // noise
	{5, 15, 4}, {6, 14, 6}, {6, 11, 6}, {6, 8, 6}, {6, 4, 8}, {0, 0, 0}
};

static int			thing_x[THINGS], thing_y[THINGS];
static unsigned		seed = 1;

static int random(int below)
{
	seed ^= seed << 7;
	seed ^= seed >> 9;
	seed ^= seed << 8;
	return seed % (unsigned)below;
}

static void draw_digit(int x, char n)
{
	for (char row = 0; row < 5; row++)
		for (char col = 0; col < 3; col++)
			bitmap_box(x + 3 * col, 14 + 3 * row, 3, 3,
				(digits[n][row] & (4 >> col)) ? K2_WHITE : K2_RGB(0, 0, 2));
}

// Drawing takes a while: at most one digit a frame, and only if it has changed.
static char		shown[3];

static void draw_score(int score, char step)
{
	static const int	scale[3] = {100, 10, 1};
	char	n = score / scale[step] % 10;
	if (n != shown[step])
	{
		draw_digit(16 + 12 * step, n);
		shown[step] = n;
	}
}

static void new_thing(char i, int x)
{
	thing_x[i] = x;
	thing_y[i] = 40 + random(120);
}

static bool held(char joy, char bit, K2Key a, K2Key b)
{
	return (joy & bit) || key_down(a) || key_down(b);
}

// Returns false if STOP was pressed.
static bool play(bool music)
{
	int			x = 60, y = 60, score = 0;
	unsigned	scroll = 0, frames = 0, late = 0, worst = 0, dazed = 0;
	bool		playing = true;

	init_bitmap();
	make_sky();
	make_tiles();
	make_maps();
	make_sprite(ship_pixels, ship_art);
	make_sprite(mine_pixels, mine_art);
	make_sprite(coin_pixels, coin_art[0]);
	make_sprite(coin_pixels + 64, coin_art[1]);
	sprite_image(0, ship_pixels, 16);
	sprite_move(0, x, y);
	sprite_show(0);
	for (char i = 0; i < THINGS; i++)
	{
		new_thing(i, 330 + 41 * i);
		sprite_image(1 + i, i < MINES ? mine_pixels : coin_pixels, 8);
		sprite_move(1 + i, thing_x[i], thing_y[i]);
		sprite_show(1 + i);
	}

	for (char i = 0; i < 3; i++)
	{
		draw_digit(16 + 12 * i, 0);
		shown[i] = 0;
	}
	if (music)
		music = stream_mp3(SONG);

	wait_frame();
	unsigned	last = frame_count();
	while (playing && !key_down(K2_KEY_STOP))
	{
		wait_frame();
		unsigned	now = frame_count(), gap = now - last - 1;
		last = now;
		late += gap;
		if (gap > worst)
			worst = gap;

		// Show what the previous pass worked out, while the beam is off screen.
		tilemap_scroll(0, scroll, 0);
		tilemap_scroll(1, (frames >> 1) % (8 * LOOP), 0);
		if (dazed && (dazed & 7) == 4)
			sprite_hide(0);
		else if (!(dazed & 7))
			sprite_show(0);
		sprite_move(0, x, y);
		for (char i = 0; i < THINGS; i++)
		{
			if (i >= MINES && (frames & 15) == i)   // turn one coin at a time
				sprite_image(1 + i, coin_pixels + ((frames & 16) ? 64 : 0), 8);
			sprite_move(1 + i, thing_x[i], thing_y[i]);
		}

		if (music)
			playing = mp3_update();
		else
			playing = frames < 3600;

		frames++;
		scroll = (scroll + 2) % (8 * LOOP);
		if (dazed)
			dazed--;

		psg_update();
		input_update();
		char	joy = joy_state(0) | joy_state(1);
		if (held(joy, K2_JOY_LEFT, K2_KEY_A, K2_KEY_LEFT) && x > 8)
			x -= 2;
		if (held(joy, K2_JOY_RIGHT, K2_KEY_D, K2_KEY_RIGHT) && x < 296)
			x += 2;
		if (held(joy, K2_JOY_UP, K2_KEY_W, K2_KEY_UP) && y > 32)
			y -= 2;
		if (held(joy, K2_JOY_DOWN, K2_KEY_S, K2_KEY_DOWN))
			y += 2;
		int		row = (y + 13) / 8;
		if (tilemap_get(0, (scroll + x + 14) / 8, row) != SKY || tilemap_get(0, (scroll + x + 2) / 8, row) != SKY)
			y -= 4;

		for (char i = 0; i < THINGS; i++)
		{
			thing_x[i] -= 2;
			if (thing_x[i] < -8)
				new_thing(i, 320 + random(30));
			else if (thing_x[i] < x + 16 && thing_x[i] + 8 > x && thing_y[i] < y + 14 && thing_y[i] + 8 > y + 2)
			{
				if (i >= MINES)
				{
					score++;
					psg_play(0, coin_sound);
					new_thing(i, 320 + random(30));
				}
				else if (!dazed)
				{
					if (score)
						score--;
					psg_play(3, mine_sound);
					dazed = 90;             // blink, and no more mines for a while
				}
			}
		}
		draw_score(score, frames % 3);
	}

	bool	stopped = key_down(K2_KEY_STOP);
	init_psg();                             // silence
	if (music && playing)
		stop_mp3();
	init_text();
	show_text();
	text_goto(0, 10);
	printf("   %s\n\n   SCORE: %d\n\n", stopped ? "STOPPED" : "TIME UP", score);
	printf("   MUSIC: %s\n", music ? "YES" : "NO");
	printf("   FRAMES: %u  LATE: %u  WORST: %u\n\n", frames, late, worst);
	return !stopped;
}

int main(void)
{
	ship_pixels = gfx_alloc(256);
	mine_pixels = gfx_alloc(64);
	coin_pixels = gfx_alloc(128);
	if (!ship_pixels || !mine_pixels || !coin_pixels || !alloc_land())
		return 1;
	init_text();
	init_input();
	init_psg();
	text_goto(0, 10);
	puts("   COIN RUN\n\n   COLLECT COINS. A RED MINE COSTS YOU ONE.\n\n   LOADING...");
	bool	music = init_sd() && init_mp3();

	do
	{
		if (!play(music))
			k2_reset();
		puts("   SPACE OR FIRE: PLAY AGAIN    STOP: LEAVE");
		do
		{
			wait_frame();
			seed += 2;
			input_update();
			if (key_down(K2_KEY_STOP))
				k2_reset();
		}
		while (!key_down(K2_KEY_SPACE) && !((joy_state(0) | joy_state(1)) & K2_JOY_BUTTON0));
	}
	while (true);
}
