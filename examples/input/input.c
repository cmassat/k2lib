// Keyboard and joystick tester. Grey keys have not been pressed yet, green ones
// have worked, and a key is yellow while it is held.
#include <k2.h>

struct Key
{
	char			key, x, y;
	const char *	label;
};

static const struct Key keys[K2_KEY_COUNT] = {
	{63, 2, 10, "STOP"},
	{4, 8, 10, "F1"},
	{5, 12, 10, "F3"},
	{6, 16, 10, "F5"},
	{3, 20, 10, "F7"},
	{51, 24, 10, "HOME"},
	{0, 30, 10, "DEL"},
	{56, 2, 12, "1"},
	{59, 5, 12, "2"},
	{8, 8, 12, "3"},
	{11, 11, 12, "4"},
	{16, 14, 12, "5"},
	{19, 17, 12, "6"},
	{24, 20, 12, "7"},
	{27, 23, 12, "8"},
	{32, 26, 12, "9"},
	{35, 29, 12, "0"},
	{40, 32, 12, "-"},
	{48, 35, 12, "="},
	{57, 38, 12, "BKSP"},
	{54, 2, 14, "TAB"},
	{62, 7, 14, "Q"},
	{9, 10, 14, "W"},
	{14, 13, 14, "E"},
	{17, 16, 14, "R"},
	{22, 19, 14, "T"},
	{25, 22, 14, "Y"},
	{30, 25, 14, "U"},
	{33, 28, 14, "I"},
	{38, 31, 14, "O"},
	{41, 34, 14, "P"},
	{46, 37, 14, "["},
	{49, 40, 14, "]"},
	{43, 2, 16, "CAPS"},
	{10, 8, 16, "A"},
	{13, 11, 16, "S"},
	{18, 14, 16, "D"},
	{21, 17, 16, "F"},
	{26, 20, 16, "G"},
	{29, 23, 16, "H"},
	{34, 26, 16, "J"},
	{37, 29, 16, "K"},
	{42, 32, 16, "L"},
	{45, 35, 16, ";"},
	{50, 38, 16, "'"},
	{1, 41, 16, "RETURN"},
	{15, 2, 18, "LSHIFT"},
	{12, 10, 18, "Z"},
	{23, 13, 18, "X"},
	{20, 16, 18, "C"},
	{31, 19, 18, "V"},
	{28, 22, 18, "B"},
	{39, 25, 18, "N"},
	{36, 28, 18, "M"},
	{47, 31, 18, ","},
	{44, 34, 18, "."},
	{55, 37, 18, "/"},
	{52, 40, 18, "RSHIFT"},
	{58, 2, 20, "CTRL"},
	{61, 8, 20, "FOENIX"},
	{53, 16, 20, "ALT"},
	{60, 21, 20, "SPACE"},
	{2, 28, 20, "LEFT"},
	{7, 34, 20, "UP"},
	{64, 38, 20, "DOWN"},
	{65, 44, 20, "RIGHT"},
	// PS/2 keyboard only
	{66, 13, 22, "\\"},
	{67, 16, 22, "`"},
	{68, 19, 22, "F2"},
	{69, 23, 22, "F4"},
	{70, 27, 22, "F6"},
	{71, 31, 22, "F8"},
};

#define BUILT_IN	66

static char			shown[K2_KEY_COUNT];
static const char	joy_name[] = "UDLR012";

static void draw_joy(char port)
{
	char	now = joy_state(port);
	text_goto(2, 28 + 2 * port);
	text_color(K2_WHITE, K2_NAVY);
	printf("JOYSTICK %d: ", port);
	for (char i = 0; i < 7; i++)
	{
		text_color((now & (1 << i)) ? K2_YELLOW : K2_GREY, K2_NAVY);
		text_char(joy_name[i]);
		text_char(' ');
	}
}

int main(void)
{
	init_text();
	init_input();
	text_goto(2, 7);
	puts("PRESS EVERY KEY");
	text_goto(2, 22);
	text_print("PS/2 ONLY:");
	for (char i = 0; i < K2_KEY_COUNT; i++)
		shown[i] = 0xff;

	char	left = BUILT_IN, x = 2, old[2] = {0xff, 0xff};
	for (;;)
	{
		input_update();

		for (char i = 0; i < K2_KEY_COUNT; i++)
		{
			char	want = key_down(keys[i].key) ? K2_YELLOW :
				shown[i] == K2_YELLOW || shown[i] == K2_GREEN ? K2_GREEN : K2_GREY;
			if (want != shown[i])
			{
				if (shown[i] == K2_GREY && i < BUILT_IN)
					left--;
				shown[i] = want;
				text_color(want, K2_NAVY);
				text_goto(keys[i].x, keys[i].y);
				text_print(keys[i].label);
				text_color(K2_WHITE, K2_NAVY);
				text_goto(40, 7);
				printf("KEYS LEFT: %d ", left);
			}
		}

		char	c;
		while ((c = key_get()) != 0)
		{
			text_color(K2_WHITE, K2_NAVY);
			text_goto(2, 24);
			printf("KEY CODE: %3d", c);
			if (c >= ' ' && c < 127)
			{
				text_goto(x, 26);
				text_char(c);
				if (++x == 78)
					x = 2;
			}
		}

		for (char p = 0; p < 2; p++)
			if (joy_state(p) != old[p])
			{
				old[p] = joy_state(p);
				draw_joy(p);
			}
		wait_frame();
	}
}
