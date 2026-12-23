#include "k2_internal.h"

// ---- SAM2695. It needs no setup and takes raw MIDI bytes at least 3.5 us apart,
// which calling far_poke for each one guarantees.

#define MIDI_DATA	0xf01da1ul
#define MIDI_TX		0xf01da4ul      // 12-bit count of bytes still to go out

static far_t	midi_at, midi_end;
static unsigned	midi_wait, midi_last;
static bool		midi_on;

__noinline void midi_send(char b)
{
	far_poke(MIDI_DATA, b);
}

static __noinline void midi_drain(void)     // bounded, in case nothing reads them
{
	for (unsigned i = 0; i < 2000; i++)
		if (!(far_peek(MIDI_TX + 1) & 15) && far_peek(MIDI_TX) < 0xc0)
			break;
}

__noinline void midi_control(char channel, char control, char value)
{
	midi_send(0xb0 | (channel & 15));
	midi_send(control & 127);
	midi_send(value & 127);
}

__noinline void midi_instrument(char channel, char program)
{
	midi_send(0xc0 | (channel & 15));
	midi_send(program & 127);
}

__noinline void midi_note(char channel, char note, char velocity)
{
	midi_send(0x90 | (channel & 15));
	midi_send(note & 127);
	midi_send(velocity & 127);
}

__noinline void midi_stop(void)
{
	midi_on = false;
	for (char i = 0; i < 16; i++)
	{
		midi_drain();
		midi_control(i, 120, 0);        // all sound off
		midi_control(i, 121, 0);        // pedals, bends and so on back to normal
	}
}

__noinline void init_midi(void)
{
	static const char	gm_on[] = {0xf0, 0x7e, 0x7f, 0x09, 0x01, 0xf7};

	init_flat_mem();
	k2_codec_open();
	midi_stop();
	for (char i = 0; i < 6; i++)
		midi_send(gm_on[i]);
}

// A song: "SMID", version 1, frames (2 bytes), then groups of: frames since the
// last group (1 byte, or 255 and 2 bytes), byte count (2 bytes), MIDI bytes.
static void midi_next(void)
{
	if (midi_at >= midi_end)
	{
		midi_on = false;
		return;
	}
	midi_wait = far_peek(midi_at++);
	if (midi_wait == 255)
	{
		far_read(&midi_wait, midi_at, 2);
		midi_at += 2;
	}
}

__noinline bool midi_play(far_t song, unsigned long size)
{
	char	head[5];
	far_read(head, song, 5);
	if (size < 10 || head[0] != 'S' || head[1] != 'M' || head[2] != 'I' || head[3] != 'D' || head[4] != 1)
		return false;
	midi_stop();
	midi_at = song + 7;
	midi_end = song + size;
	midi_last = frame_count();
	midi_on = true;
	midi_next();
	return true;
}

__noinline bool midi_update(void)
{
	unsigned	now = frame_count(), passed = now - midi_last;
	midi_last = now;
	while (midi_on && passed >= midi_wait)
	{
		passed -= midi_wait;
		unsigned	left;
		far_read(&left, midi_at, 2);
		midi_at += 2;
		if (left > (unsigned long)(midi_end - midi_at))     // damaged
		{
			midi_stop();
			break;
		}
		while (left)
		{
			char	buffer[32], n = left < 32 ? left : 32;
			midi_drain();
			far_read(buffer, midi_at, n);
			for (char i = 0; i < n; i++)
				midi_send(buffer[i]);
			midi_at += n;
			left -= n;
		}
		midi_next();
	}
	if (midi_on)
		midi_wait -= passed;
	return midi_on;
}
