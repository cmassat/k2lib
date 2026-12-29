#include "k2_internal.h"

// ---- Keyboards, mouse and joysticks. Matrix layout and protocols from Wiznet2x's
// kb.asm and kb_ps2.asm and Core2Test's input drivers. Built-in keyboard: while STATUS bit 0 is clear, 16 reads
// give 8 pairs of row header and key bits. Down and Right are bit 0 of the
// headers of rows 0 and 6.

#define KEY_DATA	0xf01dc0ul
#define KEY_STATUS	0xf01dc1ul
// The PS/2 socket has two channels, 0 and 1. One device plugged in directly is on
// channel 0, whatever it is; a Y cable also brings out channel 1.
#define PS2_CTRL	0xf01640ul  // bits 4, 5: clear FIFO 0, 1; bits 1, 3: send to 0, 1
#define PS2_OUT		0xf01641ul
#define PS2_DATA	0xf01642ul  // + channel
#define PS2_STATUS	0xf01644ul  // bits 0, 1: FIFO 0, 1 empty
#define JOY_PORT0	0xf01c00ul  // VIA0 port B, then A, then their DDRs

static const char key_plain[K2_KEY_COUNT] = {
	127, 13, K2_CH_LEFT, K2_CH_F7, K2_CH_F1, K2_CH_F3, K2_CH_F5, K2_CH_UP,
	'3', 'w', 'a', '4', 'z', 's', 'e', 0,
	'5', 'r', 'd', '6', 'c', 'f', 't', 'x',
	'7', 'y', 'g', '8', 'b', 'h', 'u', 'v',
	'9', 'i', 'j', '0', 'm', 'k', 'o', 'n',
	'-', 'p', 'l', 0, '.', ';', '[', ',',
	'=', ']', 39, K2_CH_HOME, 0, 0, 9, '/',
	'1', 8, 0, '2', ' ', 0, 'q', 27,
	K2_CH_DOWN, K2_CH_RIGHT,
	'\\', '`', K2_CH_F2, K2_CH_F4, K2_CH_F6, K2_CH_F8
};

// Shifted forms of the keys that are not letters.
static const char key_shift[] = "3#4$5%6^7&8*9(0)-_.>;:[{,<=+]}'\"/?1!2@\\|`~";

#define KEY_QUEUE	16

// Eight rows of key bits, then Down, Right and the PS/2-only keys.
static char	key_now[9];         // held on either keyboard
static char	key_optical[9], key_ps2[9];
static char	key_queue[KEY_QUEUE], key_head, key_count;
static bool	key_caps;
static char	joy_now[2];

bool key_down(char key)
{
	return key < K2_KEY_COUNT && (key_now[key >> 3] & (1 << (key & 7))) != 0;
}

static void key_put(char c)
{
	if (key_count < KEY_QUEUE)
	{
		key_queue[(key_head + key_count) & (KEY_QUEUE - 1)] = c;
		key_count++;
	}
}

static void key_pressed(char key)
{
	if (key == K2_KEY_CAPS)
		key_caps = !key_caps;

	char	c = key_plain[key];
	if (!c)
		return;

	bool	shift = key_down(K2_KEY_LSHIFT) || key_down(K2_KEY_RSHIFT);
	if (c >= 'a' && c <= 'z')
	{
		if (key_down(K2_KEY_CTRL))
			c &= 0x1f;
		else if (shift != key_caps)
			c -= 32;
	}
	else if (shift)
	{
		if (c >= K2_CH_F1)
		{
			if (key < K2_KEY_BACKSLASH)     // F1 to F2, but F2 stays
				c++;
		}
		else
			for (char i = 0; key_shift[i]; i += 2)
				if (key_shift[i] == c)
				{
					c = key_shift[i + 1];
					break;
				}
	}

	key_put(c);
}

// PS/2 scan code set 2.
#define NO_KEY	0xff
static const char ps2_keys[0x84] = {
	NO_KEY, NO_KEY, NO_KEY, K2_KEY_F5,	// $00
	K2_KEY_F3, K2_KEY_F1, K2_KEY_F2, NO_KEY,	// $04
	NO_KEY, NO_KEY, K2_KEY_F8, K2_KEY_F6,	// $08
	K2_KEY_F4, K2_KEY_TAB, K2_KEY_GRAVE, NO_KEY,	// $0C
	NO_KEY, K2_KEY_ALT, K2_KEY_LSHIFT, NO_KEY,	// $10
	K2_KEY_CTRL, K2_KEY_Q, K2_KEY_1, NO_KEY,	// $14
	NO_KEY, NO_KEY, K2_KEY_Z, K2_KEY_S,	// $18
	K2_KEY_A, K2_KEY_W, K2_KEY_2, NO_KEY,	// $1C
	NO_KEY, K2_KEY_C, K2_KEY_X, K2_KEY_D,	// $20
	K2_KEY_E, K2_KEY_4, K2_KEY_3, NO_KEY,	// $24
	NO_KEY, K2_KEY_SPACE, K2_KEY_V, K2_KEY_F,	// $28
	K2_KEY_T, K2_KEY_R, K2_KEY_5, NO_KEY,	// $2C
	NO_KEY, K2_KEY_N, K2_KEY_B, K2_KEY_H,	// $30
	K2_KEY_G, K2_KEY_Y, K2_KEY_6, NO_KEY,	// $34
	NO_KEY, NO_KEY, K2_KEY_M, K2_KEY_J,	// $38
	K2_KEY_U, K2_KEY_7, K2_KEY_8, NO_KEY,	// $3C
	NO_KEY, K2_KEY_COMMA, K2_KEY_K, K2_KEY_I,	// $40
	K2_KEY_O, K2_KEY_0, K2_KEY_9, NO_KEY,	// $44
	NO_KEY, K2_KEY_PERIOD, K2_KEY_SLASH, K2_KEY_L,	// $48
	K2_KEY_SEMICOLON, K2_KEY_P, K2_KEY_MINUS, NO_KEY,	// $4C
	NO_KEY, NO_KEY, K2_KEY_QUOTE, NO_KEY,	// $50
	K2_KEY_LBRACKET, K2_KEY_EQUALS, NO_KEY, NO_KEY,	// $54
	K2_KEY_CAPS, K2_KEY_RSHIFT, K2_KEY_RETURN, K2_KEY_RBRACKET,	// $58
	NO_KEY, K2_KEY_BACKSLASH, NO_KEY, NO_KEY,	// $5C
	NO_KEY, K2_KEY_BACKSLASH, NO_KEY, NO_KEY,	// $60
	NO_KEY, NO_KEY, K2_KEY_BACKSPACE, NO_KEY,	// $64
	NO_KEY, NO_KEY, NO_KEY, NO_KEY,	// $68
	NO_KEY, NO_KEY, NO_KEY, NO_KEY,	// $6C
	NO_KEY, NO_KEY, NO_KEY, NO_KEY,	// $70
	NO_KEY, NO_KEY, K2_KEY_STOP, NO_KEY,	// $74
	NO_KEY, NO_KEY, NO_KEY, NO_KEY,	// $78
	NO_KEY, NO_KEY, NO_KEY, NO_KEY,	// $7C
	NO_KEY, NO_KEY, NO_KEY, K2_KEY_F7,	// $80
};

// Number pad, codes $69-$7D, as if Num Lock is on. Characters only.
static const char ps2_pad[] = "1\00047\0\0\0000.2568\0\0\0+3-*9";

static char	ps2_prefix;         // bit 0: $E0 seen, bit 1: $F0 seen
static char	ps2_skip, ps2_pad_held;

static void ps2_reset(void)
{
	ps2_prefix = ps2_skip = ps2_pad_held = 0;
	for (char i = 0; i < 9; i++)
	{
		key_ps2[i] = 0;
		key_now[i] = key_optical[i];
	}
}

static void ps2_code(char code)
{
	if (ps2_skip)
	{
		ps2_skip--;
		return;
	}
	if (code == 0xe0)
	{
		ps2_prefix |= 1;
		return;
	}
	if (code == 0xf0)
	{
		ps2_prefix |= 2;
		return;
	}
	if (code == 0xe1)               // Pause: seven more bytes, no release
	{
		ps2_skip = 7;
		return;
	}
	if (code == 0xaa || code == 0 || code == 0xff)
	{
		ps2_reset();                // plugged in, or lost data: free all keys
		return;
	}

	bool	extended = (ps2_prefix & 1) != 0, up = (ps2_prefix & 2) != 0;
	ps2_prefix = 0;

	char	key = NO_KEY;
	if (extended)
		switch (code)
		{
		case 0x11:	key = K2_KEY_ALT; break;
		case 0x14:	key = K2_KEY_CTRL; break;
		case 0x1f:
		case 0x27:	key = K2_KEY_FOENIX; break;
		case 0x4a:	key = K2_KEY_SLASH; break;
		case 0x5a:	key = K2_KEY_RETURN; break;
		case 0x6b:	key = K2_KEY_LEFT; break;
		case 0x6c:	key = K2_KEY_HOME; break;
		case 0x71:	key = K2_KEY_DELETE; break;
		case 0x72:	key = K2_KEY_DOWN; break;
		case 0x74:	key = K2_KEY_RIGHT; break;
		case 0x75:	key = K2_KEY_UP; break;
		}
	else if (code >= 0x69 && code <= 0x7d && ps2_pad[code - 0x69])
	{
		if (up)
			ps2_pad_held = 0;
		else if (ps2_pad_held != code)
		{
			ps2_pad_held = code;
			key_put(ps2_pad[code - 0x69]);
		}
		return;
	}
	else if (code < 0x84)
		key = ps2_keys[code];

	if (key == NO_KEY)
		return;

	char	row = key >> 3, bit = 1 << (key & 7);
	if (up)
	{
		key_ps2[row] &= ~bit;
		if (!(key_optical[row] & bit))
			key_now[row] &= ~bit;
	}
	else
	{
		key_ps2[row] |= bit;
		if (!(key_now[row] & bit))  // else the keyboard is auto-repeating
		{
			key_now[row] |= bit;
			key_pressed(key);
		}
	}
}

// ---- Mouse: three bytes for each report. Positions are the pointer's, 640 x 480.

#define NO_MOUSE	0xff
int		k2_mouse_x = 320, k2_mouse_y = 240;
char	k2_mouse_now, k2_mouse_new, k2_mouse_channel = NO_MOUSE;
static char	mouse_packet[3], mouse_count, mouse_idle;

void k2_mouse_place(int x, int y)
{
	k2_mouse_x = x < 0 ? 0 : x > 639 ? 639 : x;
	k2_mouse_y = y < 0 ? 0 : y > 479 ? 479 : y;
	far_poke(MOUSE_X, k2_mouse_x & 0xff);
	far_poke(MOUSE_X + 1, k2_mouse_x >> 8);
	far_poke(MOUSE_Y, k2_mouse_y & 0xff);
	far_poke(MOUSE_Y + 1, k2_mouse_y >> 8);
}

// The first byte always has bit 3 set; $FA and $FE are answers to commands.
static bool mouse_head(char v)
{
	return (v & 8) && v != 0xfa && v != 0xfe;
}

static void mouse_byte(char v)
{
	if (!mouse_count && !mouse_head(v))
		return;
	mouse_packet[mouse_count++] = v;
	if (mouse_count < 3)
		return;

	char	head = mouse_packet[0], x = mouse_packet[1], y = mouse_packet[2];
	// More than 127 at once is not a hand's movement: a byte was lost, and this is the end
	// of one report and the start of the next. Look for that start.
	if ((head & 0xc0) || ((head << 3) ^ x) & 0x80 || ((head << 2) ^ y) & 0x80)
	{
		mouse_count = 0;
		if (mouse_head(x))
		{
			mouse_packet[0] = x;
			mouse_packet[1] = y;
			mouse_count = 2;
		}
		else if (mouse_head(y))
		{
			mouse_packet[0] = y;
			mouse_count = 1;
		}
		return;
	}
	mouse_count = mouse_idle = 0;

	k2_mouse_new |= head & 7 & ~k2_mouse_now;
	k2_mouse_now = head & 7;
	int		dx = x, dy = y;
	if (head & 0x10)
		dx -= 256;
	if (head & 0x20)
		dy -= 256;
	if (dx || dy)
		k2_mouse_place(k2_mouse_x + dx, k2_mouse_y - dy);
}

// ---- What is on which channel? Asked to identify itself ($F2), a mouse answers
// $FA $00 and a keyboard $FA $AB $83. Plugged in, a mouse sends $AA $00 and a
// keyboard $AA. It is not reset, as the K2 has it set up already.

static char	ps2_last[2];            // byte before this one
static bool	ps2_late[2];            // one byte is still in the data register
static bool	ps2_check[2];           // look there once more in the next update
static char	ps2_seen[2];            // what the last read gave
static bool	ps2_keyboard[2];
static char	ps2_wait;               // updates left for channel 0 to answer

static void ps2_send(char ch, char v)
{
	far_poke(PS2_OUT, v);
	far_poke(PS2_CTRL, ch ? 0x08 : 0x02);
	far_poke(PS2_CTRL, 0);
}

static void ps2_byte(char ch, char v)
{
	char	last = ps2_last[ch];
	ps2_last[ch] = v;

	if (v == 0 && (last == 0xaa || last == 0xfa) &&
		(k2_mouse_channel == NO_MOUSE || (k2_mouse_channel == ch && last == 0xaa && mouse_count == 1)))
	{
		k2_mouse_channel = ch;
		ps2_keyboard[ch] = false;
		mouse_count = 0;
		ps2_send(ch, 0xf4);         // start reporting
	}
	else if (k2_mouse_channel == ch)
		mouse_byte(v);
	else if (v == 0xfa || v == 0xab)
		;
	else if (v == 0x83 && last == 0xab)
		ps2_keyboard[ch] = true;
	else
	{
		if (v == 0xaa)
			ps2_keyboard[ch] = true;
		if (ps2_keyboard[ch])
			ps2_code(v);
	}
}

// Reading the data register gives the byte before, and moves the next one into it.
// So the newest byte takes one more read, with the FIFO empty. If another byte comes just
// before that read, it is in the register now and nothing tells: the FIFO is empty again.
// But then the next read gives something else than this one did, and that is how it is
// found. Only a byte with the same value would be missed.
static void ps2_update(char ch)
{
	// Bounded, so a faulty device cannot hang the program.
	for (char n = 0; n < 32; n++)
	{
		// Bytes of a mouse's report follow each other closely, often with the same value.
		// So leave the newest one until the next comes, except the last one of a report.
		// $AA $00 is a mouse that was plugged in.
		bool	newest = k2_mouse_channel == ch ?
			ps2_late[ch] && (mouse_count == 2 || ps2_last[ch] == 0xaa) : ps2_late[ch] || ps2_check[ch];
		bool	more = !(far_peek(PS2_STATUS) & (1 << ch));
		if (!more && !newest)
			return;
		char	v = far_peek(PS2_DATA + ch);    // soon after the status
		bool	fresh = ps2_late[ch] || v != ps2_seen[ch];
		ps2_seen[ch] = v;
		ps2_late[ch] = more;
		ps2_check[ch] = !more && fresh;
		if (fresh)
			ps2_byte(ch, v);
		if (!more)
			return;
	}
}

void init_input(void)
{
	init_flat_mem();
	far_poke(JOY_PORT0 + 2, 0);     // both joystick ports are inputs
	far_poke(JOY_PORT0 + 3, 0);
	far_poke(PS2_CTRL, 0x30);
	far_poke(PS2_CTRL, 0);
	for (char ch = 0; ch < 2; ch++)
	{
		ps2_last[ch] = 0;
		ps2_seen[ch] = far_peek(PS2_DATA + ch);     // an old one
		ps2_late[ch] = ps2_check[ch] = ps2_keyboard[ch] = false;
	}
	k2_mouse_channel = NO_MOUSE;
	k2_mouse_now = k2_mouse_new = mouse_count = 0;
	ps2_wait = 6;
	ps2_send(0, 0xf2);
	for (char i = 0; i < 9; i++)
		key_optical[i] = 0;
	ps2_reset();
	key_count = 0;
	key_caps = false;
	joy_now[0] = joy_now[1] = 0;
}

static void optical_update(void)
{
	char	extra = 0;
	for (char row = 0; row < 8; row++)
	{
		char	head = far_peek(KEY_DATA);
		if (row == 0)
			extra = head & 1;
		else if (row == 6)
			extra |= (head & 1) << 1;
		key_optical[row] = far_peek(KEY_DATA);
	}
	key_optical[8] = extra;

	// All rows are in place first, so Shift counts whichever row it is in.
	char	fresh[9];
	for (char i = 0; i < 9; i++)
	{
		char	now = key_optical[i] | key_ps2[i];
		fresh[i] = now & ~key_now[i];
		key_now[i] = now;
	}
	for (char i = 0; i < 9; i++)
	{
		char	f = fresh[i];
		for (char b = 0; f; b++, f >>= 1)
			if (f & 1)
				key_pressed((i << 3) | b);
	}
}

void input_update(void)
{
	joy_now[0] = ~far_peek(JOY_PORT0) & 0x7f;
	joy_now[1] = ~far_peek(JOY_PORT0 + 1) & 0x7f;

	if (!(far_peek(KEY_STATUS) & 1))
		optical_update();

	k2_mouse_new = 0;
	ps2_update(0);
	ps2_update(1);
	if (ps2_wait && !--ps2_wait)
	{
		// Some keyboards never answer, so take what is on channel 0 for one.
		if (k2_mouse_channel != 0)
			ps2_keyboard[0] = true;
		ps2_send(1, 0xf2);
	}
	if (mouse_count && ++mouse_idle > 8)
	{
		mouse_count = mouse_idle = 0;   // the rest of that report is not coming
		ps2_late[k2_mouse_channel] = false;
		ps2_seen[k2_mouse_channel] = far_peek(PS2_DATA + k2_mouse_channel);
	}
}

char key_get(void)
{
	if (!key_count)
		return 0;
	char	c = key_queue[key_head];
	key_head = (key_head + 1) & (KEY_QUEUE - 1);
	key_count--;
	return c;
}

char joy_state(char port)
{
	return joy_now[port & 1];
}
