// What is plugged into the PS/2 socket? Resets both channels and prints every
// byte that comes back: a mouse answers FA AA 00, a keyboard FA AA. Then a
// mouse is switched on, and the latest bytes of both channels are shown.
#include <k2.h>

#define CTRL	0xf01640ul
#define OUT		0xf01641ul
#define DATA	0xf01642ul          // + channel
#define STATUS	0xf01644ul

static char	got[2][8], count[2];

static void send(char ch, char v)
{
	far_poke(OUT, v);
	far_poke(CTRL, ch ? 0x08 : 0x02);
	far_poke(CTRL, 0);
}

static bool receive(char ch, char * v)
{
	if (far_peek(STATUS) & (1 << ch))
		return false;
	*v = far_peek(DATA + ch);
	return true;
}

int main(void)
{
	init_text();
	text_goto(0, 4);
	for (char ch = 0; ch < 2; ch++)
	{
		far_poke(CTRL, 0x30);
		far_poke(CTRL, 0);
		wait_frame();
		printf("CHANNEL %d: STATUS %02x, RESET:", ch, far_peek(STATUS));
		send(ch, 0xff);
		char	v, seen[8], n = 0;
		for (char f = 0; f < 90; f++)
		{
			wait_frame();
			while (receive(ch, &v))
			{
				printf(" %02x@%d", v, f);
				if (n < 8)
					seen[n++] = v;
			}
		}
		bool	mouse = n >= 3 && seen[n - 2] == 0xaa && seen[n - 1] == 0;
		printf(" STATUS %02x %s\n", far_peek(STATUS), mouse ? "MOUSE" : n ? "OTHER" : "NOTHING");
		if (mouse)
		{
			send(ch, 0xf4);
			printf("  ENABLE:");
			for (char f = 0; f < 10; f++)
			{
				wait_frame();
				while (receive(ch, &v))
					printf(" %02x", v);
			}
			puts("");
		}
	}
	puts("\nMOVE THE MOUSE, PRESS ITS BUTTONS, AND TYPE ON THE PS/2 KEYBOARD");
	unsigned	total[2] = {0, 0};
	for (;;)
	{
		wait_frame();
		for (char ch = 0; ch < 2; ch++)
		{
			char	v;
			for (char k = 0; k < 32 && receive(ch, &v); k++)
			{
				for (char i = 0; i < 7; i++)
					got[ch][i] = got[ch][i + 1];
				got[ch][7] = v;
				total[ch]++;
			}
			text_goto(0, 14 + 2 * ch);
			printf("CHANNEL %d: %5u BYTES, LATEST", ch, total[ch]);
			for (char i = 0; i < 8; i++)
				printf(" %02x", got[ch][i]);
		}
	}
}
