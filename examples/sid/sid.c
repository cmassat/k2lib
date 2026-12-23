// The two SIDs: each waveform on the left and then the right, then a chord
// played by all six voices.
#include <k2.h>

static void rest(char frames)
{
	while (frames--)
		wait_frame();
}

int main(void)
{
	static const K2Wave			waves[4] = {K2_TRIANGLE, K2_SAW, K2_PULSE, K2_NOISE};
	static const char * const	names[4] = {"TRIANGLE", "SAW", "PULSE", "NOISE"};
	static const unsigned		chord[3] = {440, 554, 659};

	init_text();
	init_sid();
	text_goto(0, 6);
	puts("   STEREO SID\n");

	for (char w = 0; w < 4; w++)
		for (char side = 0; side < 2; side++)
		{
			char	voice = side ? 3 : 0;
			printf("   %-9s %s\n", names[w], side ? "RIGHT" : "LEFT");
			sid_voice(voice, waves[w], 0, 0, 15, 4);
			sid_note(voice, w == 3 ? 2000 : side ? 880 : 440);
			rest(40);
			sid_release(voice);
			rest(20);
		}

	puts("\n   CHORD");
	for (char i = 0; i < 6; i++)
		sid_voice(i, i < 3 ? K2_PULSE : K2_SAW, 2, 8, 8, 9);
	for (char i = 0; i < 3; i++)
	{
		sid_note(i, chord[i]);              // left
		sid_note(i + 3, chord[i] / 2);      // right, an octave lower
		rest(15);
	}
	rest(60);
	for (char i = 0; i < 6; i++)
		sid_release(i);
	rest(60);
	puts("\n   SID DONE");
	return 0;
}
