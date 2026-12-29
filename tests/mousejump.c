// Does the pointer jump, or a held button flicker, when bytes come at any moment? With
// tests/mousestream.py in the emulator. On a K2, hold the left button and move about.
#include <k2.h>

int main(void)
{
	unsigned	jumps = 0, letgo = 0, moves = 0, start;
	init_text();
	init_input();
	for (char i = 0; i < 30; i++)
	{
		wait_frame();
		input_update();
	}
	start = frame_count();
	int			x = mouse_x(), y = mouse_y();
	bool		held = false;
	while (frame_count() - start < 900)
	{
		wait_frame();
		input_update();
		int		dx = mouse_x() - x, dy = mouse_y() - y;
		if (dx || dy)
			moves++;
		if (dx > 40 || dx < -40 || dy > 40 || dy < -40)
			jumps++;
		x += dx;
		y += dy;
		if (held && !mouse_down(K2_MOUSE_LEFT))
			letgo++;
		held = mouse_down(K2_MOUSE_LEFT);
	}
	printf("MOVES %u  JUMPS %u  LET GO %u  AT %d %d\n", moves, jumps, letgo, x, y);
	return 0;
}
