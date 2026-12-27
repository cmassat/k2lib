#include "k2_internal.h"

// ---- SIDs. Their registers cannot be read back.

#define SID_LEFT	0xf01400ul      // the right one is $100 further on
#define SYS1		0xf016a1ul
#define SID_STEREO	0x08            // off after power-on: both SIDs in both speakers

static char		sid_wave[6];

__noinline void sid_write(char chip, char reg, char value)
{
	far_poke(SID_LEFT + ((unsigned)(chip & 1) << 8) + (reg & 31), value);
}

static __noinline void sid_voice_write(char voice, char reg, char value)
{
	char	chip = 0;
	if (voice >= 3)
	{
		voice -= 3;
		chip = 1;
	}
	sid_write(chip, 7 * voice + reg, value);
}

__noinline void sid_pulse(char voice, unsigned width)
{
	sid_voice_write(voice, 2, (char)width);
	sid_voice_write(voice, 3, (char)(width >> 8) & 15);
}

__noinline void init_sid(void)
{
	init_flat_mem();
	k2_codec_open();
	far_poke(SYS1, far_peek(SYS1) | SID_STEREO);
	for (char chip = 0; chip < 2; chip++)
	{
		for (char i = 0; i < 24; i++)
			sid_write(chip, i, 0);
		sid_write(chip, 24, 15);
	}
	for (char i = 0; i < 6; i++)
	{
		sid_wave[i] = K2_TRIANGLE;
		sid_pulse(i, 2048);
	}
}

__noinline void sid_voice(char voice, K2Wave wave, char attack, char decay, char sustain, char release)
{
	if (voice < 6)
	{
		sid_wave[voice] = wave;
		sid_voice_write(voice, 5, (attack << 4) | (decay & 15));
		sid_voice_write(voice, 6, (sustain << 4) | (release & 15));
	}
}

__noinline void sid_pitch(char voice, unsigned hz)
{
	// 2^24 / 954,545 Hz = 17.58. The clock was measured on a K2 by microphone:
	// 14.318 MHz / 15, slower than a C64's, so C64 note tables sound flat.
	unsigned	n = (unsigned)((unsigned long)hz * 1125 >> 6);
	sid_voice_write(voice, 0, (char)n);
	sid_voice_write(voice, 1, (char)(n >> 8));
}

__noinline void sid_release(char voice)
{
	if (voice < 6)
		sid_voice_write(voice, 4, sid_wave[voice]);
}

__noinline void sid_note(char voice, unsigned hz)
{
	if (voice < 6)
	{
		sid_release(voice);             // so that it starts again if still on
		sid_pitch(voice, hz);
		sid_voice_write(voice, 4, sid_wave[voice] | 1);
	}
}
