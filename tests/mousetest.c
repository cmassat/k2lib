// Mouse and PS/2 keyboard, live. Move, click and type; STOP restarts the K2, which
// must start up normally with the mouse still plugged in.
#include <k2.h>

int main(void)
{
	init_text();
	init_input();
	mouse_show(true);
	text_goto(2, 5);
	text_print("MOVE THE MOUSE, CLICK AND TYPE. STOP ENDS IT.");

	unsigned	clicks[3] = {0, 0, 0};
	char		column = 0;
	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		input_update();
		for (char i = 0; i < 3; i++)
			if (mouse_clicked(1 << i))
				clicks[i]++;
		text_goto(2, 8);
		printf("MOUSE: %s  X %d  Y %d    ", mouse_found() ? "YES" : "NO ", mouse_x(), mouse_y());
		text_goto(2, 10);
		printf("HELD: %d %d %d  CLICKS: %u %u %u  ", mouse_down(K2_MOUSE_LEFT), mouse_down(K2_MOUSE_RIGHT),
			mouse_down(K2_MOUSE_MIDDLE), clicks[0], clicks[1], clicks[2]);
		char	c = key_get();
		if (c >= ' ' && c < 127)
		{
			text_goto(2 + column, 12);
			text_char(c);
			column = (column + 1) % 70;
		}
		if (mouse_clicked(K2_MOUSE_LEFT))   // a star where the pointer is
		{
			char	row = mouse_y() / 4;
			if (row > 13)
			{
				text_goto(mouse_x() / 4, row);
				text_char('*');
			}
		}
	}
	k2_reset();
	return 0;
}
