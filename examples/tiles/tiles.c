// Two tile maps scrolling at different speeds behind a ship. Hold a direction on
// a joystick, WASD or the arrow keys to fly; the ground pushes the ship up.
// STOP (Esc) ends the demo.
#include <k2.h>

#include "land.h"

int main(void)
{
	far_t ship_pixels = gfx_alloc(256);
	if (!ship_pixels || !alloc_land())
		return 1;
	int			x = 60, y = 60, hits = 0;
	unsigned	scroll = 0, frames = 0;

	init_input();
	init_bitmap();
	make_sky();
	make_tiles();
	make_maps();

	make_sprite(ship_pixels, ship_art);
	sprite_image(0, ship_pixels, 16);
	sprite_move(0, x, y);
	sprite_show(0);

	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		tilemap_scroll(0, scroll, 0);
		tilemap_scroll(1, (frames >> 1) % (8 * LOOP), 0);
		sprite_move(0, x, y);

		frames++;
		scroll = (scroll + 2) % (8 * LOOP);
		input_update();
		char	joy = joy_state(0) | joy_state(1);
		if (((joy & K2_JOY_LEFT) || key_down(K2_KEY_A) || key_down(K2_KEY_LEFT)) && x > 8)
			x -= 2;
		if (((joy & K2_JOY_RIGHT) || key_down(K2_KEY_D) || key_down(K2_KEY_RIGHT)) && x < 296)
			x += 2;
		if (((joy & K2_JOY_UP) || key_down(K2_KEY_W) || key_down(K2_KEY_UP)) && y > 8)
			y -= 2;
		if ((joy & K2_JOY_DOWN) || key_down(K2_KEY_S) || key_down(K2_KEY_DOWN))
			y += 2;

		// What is under the ship's nose and tail?
		int		row = (y + 13) / 8;
		if (tilemap_get(0, (scroll + x + 14) / 8, row) != SKY || tilemap_get(0, (scroll + x + 2) / 8, row) != SKY)
		{
			y -= 4;
			hits++;
		}
	}

	init_text();
	show_text();
	printf("\n\n\n\nFRAMES: %u  GROUND: %s\n", frames, hits ? "TOUCHED" : "CLEAR");
	return 0;
}
