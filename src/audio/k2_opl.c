#include "k2_internal.h"

// ---- YMF262 (OPL3), and VGM songs for it. The registers cannot be read back.
// The chip needs 2.2 us between writes, which calling far_poke guarantees.

#define OPL_LOW		0xf01580ul      // register number, $000-$0ff
#define OPL_DATA	0xf01581ul
#define OPL_HIGH	0xf01582ul      // register number, $100-$1ff
#define OPL_NEW		0x105           // 1: OPL3, 0: act as an OPL2

static char		opl_key[18];        // last value of each voice's $B0 register

__noinline void opl_write(unsigned reg, char value)
{
	far_poke(reg & 0x100 ? OPL_HIGH : OPL_LOW, (char)reg);
	far_poke(OPL_DATA, value);
}

// Both halves of the chip, all notes off, nothing left from a previous song.
static __noinline void opl_quiet(void)
{
	opl_write(OPL_NEW, 1);              // or the upper half does not listen
	opl_write(0x104, 0);                // no four-operator voices
	for (unsigned half = 0; half < 0x200; half += 0x100)
	{
		for (char i = 0; i < 9; i++)
		{
			opl_write(half + 0xb0 + i, 0);
			opl_write(half + 0xa0 + i, 0);
			opl_write(half + 0xc0 + i, 0);
		}
		for (char i = 0; i < 22; i++)
		{
			opl_write(half + 0x40 + i, 0x3f);   // quietest
			opl_write(half + 0x80 + i, 0x0f);   // fastest release
			opl_write(half + 0x20 + i, 0);
			opl_write(half + 0x60 + i, 0);
			opl_write(half + 0xe0 + i, 0);
		}
	}
	opl_write(0xbd, 0);                 // no drum mode
	opl_write(0x08, 0);
	opl_write(0x01, 0x20);              // an OPL2 song may use all waveforms
	for (char i = 0; i < 18; i++)
		opl_key[i] = 0;
}

static unsigned opl_base(char voice)
{
	return voice < 9 ? voice : 0x100 - 9 + voice;
}

__noinline void opl_voice(char voice, const K2OplVoice * sound)
{
	if (voice >= 18)
		return;
	unsigned	base = opl_base(voice);
	char		n = (char)base, slot = n + (n / 3) * 5;     // 0-2, 8-10, 16-18
	unsigned	op = (base & 0x100) + slot;

	opl_release(voice);
	for (char i = 0; i < 5; i++)
	{
		unsigned	reg = op + (i == 4 ? 0xe0 : 0x20 + 0x20 * i);
		opl_write(reg, sound->modulator[i]);
		opl_write(reg + 3, sound->carrier[i]);
	}
	opl_write(base + 0xc0, (sound->feedback & 15) | 0x30);      // both speakers
}

__noinline void init_opl(void)
{
	static const K2OplVoice	piano = {
		{0x01, 0x1a, 0xf2, 0x54, 0}, {0x01, 0x04, 0xf2, 0x75, 0}, 6
	};

	init_flat_mem();
	k2_codec_open();
	opl_quiet();
	for (char i = 0; i < 18; i++)
		opl_voice(i, &piano);
}

__noinline void opl_pitch(char voice, unsigned hz)
{
	if (voice >= 18)
		return;
	// 2^20 / 49,716 Hz = 21.091, doubled here so that the result can be rounded.
	unsigned long	n = (unsigned long)hz * 43195 >> 10;
	char			block = 0;
	while (n >= 2047)
	{
		n >>= 1;
		block++;
	}
	unsigned	f = ((unsigned)n + 1) >> 1;
	if (block > 7)
	{
		block = 7;
		f = 1023;
	}
	unsigned	base = opl_base(voice);
	opl_key[voice] = (opl_key[voice] & 0x20) | (block << 2) | (char)(f >> 8);
	opl_write(base + 0xa0, (char)f);
	opl_write(base + 0xb0, opl_key[voice]);
}

__noinline void opl_release(char voice)
{
	if (voice < 18)
	{
		opl_key[voice] &= 0x1f;
		opl_write(opl_base(voice) + 0xb0, opl_key[voice]);
	}
}

__noinline void opl_note(char voice, unsigned hz)
{
	if (voice < 18)
	{
		opl_release(voice);             // so that it starts again if still on
		opl_pitch(voice, hz);
		opl_key[voice] |= 0x20;
		opl_write(opl_base(voice) + 0xb0, opl_key[voice]);
	}
}

// ---- VGM. The driver sends the writes up to the next wait; waits are counted in
// samples, 44,100 to the second and so 735 to a frame.

static far_t	vgm_at, vgm_end, vgm_again;     // vgm_again: where to loop to, or 0
static unsigned	vgm_wait, vgm_last;
static bool		vgm_on;

static __noinline void vgm_run(void)	{ __asm volatile { jsr 0x2033 } }

__noinline void vgm_stop(void)
{
	vgm_on = false;
	opl_quiet();
}

static __noinline void vgm_next(void)
{
	bool	looped = false;
	for (;;)
	{
		fargs.addr = (unsigned)vgm_at;
		fargs.bank = (char)(vgm_at >> 16);
		bargs.b[3] = (char)vgm_end;
		bargs.b[4] = (char)(vgm_end >> 8);
		bargs.b[5] = (char)(vgm_end >> 16);
		vgm_run();
		unsigned	at = fargs.addr;
		char		bank = fargs.bank;
		vgm_at = ((far_t)bank << 16) | at;
		at = bargs.b[7];
		vgm_wait = (at << 8) | bargs.b[6];
		if (vgm_wait)
			return;
		if (!vgm_again || looped)       // the end, or a loop without any waits
		{
			vgm_stop();
			return;
		}
		vgm_at = vgm_again;
		looped = true;
	}
}

__noinline bool vgm_play(far_t song, unsigned long size, bool loop)
{
	static unsigned long	head[24];   // the header's fields, by offset / 4

	far_read(head, song, sizeof(head));
	if (size < 0x80 || head[0] != 0x206d6756ul || head[2] < 0x151)
		return false;
	unsigned long	start = head[0x34 / 4] + 0x34, end = size, tag = head[0x14 / 4];
	if (start < 0x54 || start >= size)
		return false;
	// An OPL2, OPL or OPL3 clock, as far as the header reaches
	if (!head[0x50 / 4] && !(start >= 0x58 && head[0x54 / 4]) && !(start >= 0x60 && head[0x5c / 4]))
		return false;
	// Some songs have no end mark: the title tag comes straight after the data.
	tag += 0x14;
	if (tag > start && tag < size)
		end = tag;

	vgm_stop();
	opl_write(OPL_NEW, 0);              // OPL3 songs switch it on themselves
	vgm_at = song + start;
	vgm_end = song + end;
	vgm_again = 0;
	if (loop)
	{
		unsigned long	again = head[0x1c / 4] + 0x1c;
		vgm_again = song + (again > start && again < end ? again : start);
	}
	vgm_last = frame_count();
	vgm_wait = 0;
	vgm_on = true;
	return true;
}

__noinline bool vgm_update(void)
{
	unsigned		now = frame_count();
	unsigned long	passed = (unsigned long)(now - vgm_last) * 735;
	vgm_last = now;
	while (vgm_on && passed >= vgm_wait)
	{
		passed -= vgm_wait;
		vgm_next();
	}
	if (vgm_on)
		vgm_wait -= (unsigned)passed;
	return vgm_on;
}
