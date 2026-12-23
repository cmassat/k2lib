// PSG test: a scale on each voice, a hiss, then the coin sound of examples/game.
#include <k2.h>

static const K2Note scale[] = {
	{440, 12, 30}, {660, 12, 30}, {880, 12, 30}, {1760, 12, 30}, {0, 0, 0}
};
static const K2Note hiss[] = {{4, 12, 30}, {0, 0, 0}};
static const K2Note coin[] = {
	{988, 12, 4}, {1319, 12, 6}, {1319, 9, 6}, {1319, 6, 6}, {1319, 3, 6}, {0, 0, 0}
};

static void play(char voice, const K2Note * notes, char frames)
{
	psg_play(voice, notes);
	for (char i = 0; i < frames; i++)
	{
		wait_frame();
		psg_update();
	}
}

int main(void)
{
	init_text();
	init_psg();
	text_goto(0, 4);
	play(0, scale, 150);
	play(1, scale, 150);
	play(2, scale, 150);
	play(3, hiss, 60);
	play(0, coin, 60);
	play(0, coin, 60);
	puts("PSGTEST DONE");
	return 0;
}
