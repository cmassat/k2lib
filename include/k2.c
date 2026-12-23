#include "k2.h"

#pragma data(k2drv)
__export const char k2_driver[] = {
#embed "k2drv.bin"
};
#pragma data(data)

// Argument block shared with src/k2drv.asm. Everything is volatile because
// the compiler cannot see the driver reading it.
struct K2FarArgs
{
	volatile unsigned	addr;
	volatile char		bank;
	volatile unsigned	near;
	volatile unsigned	len;
};

struct K2ByteArgs
{
	volatile char		b[8];
};

#define fargs	(*(struct K2FarArgs *)0x00e0)
#define bargs	(*(struct K2ByteArgs *)0x00e0)

// The compiler works out what a function reads and writes from its C code. A
// bare jsr looks like it touches nothing, and callers would then keep stale
// copies of variables, or never store them. One volatile access through the
// caller's pointer marks the function as reading or writing any memory.
#define DRIVER_READS(p)		(bargs.b[7] = *(const volatile char *)(p))
#define DRIVER_WRITES(p)	(*(volatile char *)(p) = *(volatile char *)(p))

__noinline void init_native_mode(void)	{ __asm volatile { jsr 0x2003 } }
__noinline void init_flat_mem(void)		{ __asm volatile { jsr 0x2006 } }
__noinline void init_text(void)			{ __asm volatile { jsr 0x2009 } }

__noinline void far_read(void * dst, far_t src, unsigned len)
{
	fargs.addr = (unsigned)src;
	fargs.bank = (char)(src >> 16);
	fargs.near = (unsigned)dst;
	fargs.len = len;
	DRIVER_WRITES(dst);
	__asm volatile { jsr 0x200c }
}

__noinline void far_write(far_t dst, const void * src, unsigned len)
{
	fargs.addr = (unsigned)dst;
	fargs.bank = (char)(dst >> 16);
	fargs.near = (unsigned)src;
	fargs.len = len;
	DRIVER_READS(src);
	__asm volatile { jsr 0x200f }
}

__noinline void far_fill(far_t dst, char value, unsigned len)
{
	fargs.addr = (unsigned)dst;
	fargs.bank = (char)(dst >> 16);
	fargs.near = value;
	fargs.len = len;
	__asm volatile { jsr 0x2012 }
}

__noinline char far_peek(far_t addr)
{
	fargs.addr = (unsigned)addr;
	fargs.bank = (char)(addr >> 16);
	__asm volatile { jsr 0x2015 }
	return bargs.b[3];
}

__noinline void far_poke(far_t addr, char value)
{
	fargs.addr = (unsigned)addr;
	fargs.bank = (char)(addr >> 16);
	bargs.b[3] = value;
	__asm volatile { jsr 0x2018 }
}

static far_t io_addr(char page, unsigned addr)
{
	return 0xf00000ul + (unsigned)(((unsigned)(page & 7) << 13) | (addr & 0x1fff));
}

char io_read(char page, unsigned addr)
{
	return far_peek(io_addr(page, addr));
}

void io_write(char page, unsigned addr, char value)
{
	far_poke(io_addr(page, addr), value);
}

__noinline void text_char(char c)
{
	bargs.b[0] = c;
	__asm volatile { jsr 0x201b }
}

__noinline void text_print(const char * str)
{
	fargs.addr = (unsigned)str;
	DRIVER_READS(str);
	__asm volatile { jsr 0x201e }
}

__noinline void text_goto(char x, char y)
{
	bargs.b[0] = x;
	bargs.b[1] = y;
	__asm volatile { jsr 0x2021 }
}

__noinline void text_color(char fg, char bg)
{
	bargs.b[0] = fg;
	bargs.b[1] = bg;
	__asm volatile { jsr 0x2024 }
}

__noinline void text_clear(void)	{ __asm volatile { jsr 0x2027 } }

__noinline unsigned frame_count(void)
{
	__asm volatile { jsr 0x202a }
	return fargs.addr;
}

__noinline void wait_frame(void)	{ __asm volatile { jsr 0x202d } }
__noinline void k2_halt(void)		{ __asm volatile { jmp 0x2030 } }

// Linked only into programs that call init_sd().
static const char k2_file_module[] = {
#embed "k2file.bin"
};

static bool	k2_sd_loaded;       // the jump table at $C000 exists
static char	k2_load_error;

static __noinline void sd_start(void)	{ __asm volatile { jsr 0xc000 } }

bool init_sd(void)
{
	init_flat_mem();
	k2_load_error = 0;
	far_write(0xc000ul, k2_file_module, sizeof(k2_file_module));
	k2_sd_loaded = true;
	sd_start();
	return bargs.b[0] == 0;
}

__noinline bool open_file(const char * name)
{
	k2_load_error = 0;
	if (!k2_sd_loaded)
		return false;
	fargs.addr = (unsigned)name;
	DRIVER_READS(name);
	__asm volatile { jsr 0xc003 }
	return bargs.b[0] == 0;
}

__noinline unsigned read_file(void * dst, unsigned len)
{
	if (!k2_sd_loaded)
		return 0;
	k2_load_error = 0;
	fargs.addr = (unsigned)dst;
	fargs.bank = 0;
	fargs.near = len;
	bargs.b[5] = 0;
	DRIVER_WRITES(dst);
	__asm volatile { jsr 0xc006 }
	return fargs.near;
}

__noinline unsigned long read_file_far(far_t dst, unsigned long len)
{
	if (!k2_sd_loaded)
		return 0;
	if (len > 0xfffffful)
		len = 0xfffffful;
	k2_load_error = 0;
	fargs.addr = (unsigned)dst;
	fargs.bank = (char)(dst >> 16);
	fargs.near = (unsigned)len;
	bargs.b[5] = (char)(len >> 16);
	__asm volatile { jsr 0xc006 }
	return fargs.near | ((unsigned long)bargs.b[5] << 16);
}

__noinline void close_file(void)
{
	if (k2_sd_loaded)
		__asm volatile { jsr 0xc009 }
}

static __noinline void file_info(void)	{ __asm volatile { jsr 0xc00c } }

unsigned long file_size(void)
{
	if (!k2_sd_loaded)
		return 0;
	file_info();
	return *(volatile unsigned long *)0x00e0;
}

char file_error(void)
{
	if (!k2_sd_loaded)
		return K2_FILE_NOT_OPEN;
	if (k2_load_error)
		return k2_load_error;
	file_info();
	return bargs.b[4];
}

bool load_file(const char * name, far_t dst, unsigned long max)
{
	if (!open_file(name))
		return false;
	unsigned long	size = file_size();
	bool			ok = false;
	if (size > max || size > 0xfffffful)
		k2_load_error = K2_FILE_TOO_BIG;
	else
		ok = read_file_far(dst, size) == size;
	close_file();
	return ok;
}

static const char k2_mp3_module[] = {
#embed "k2mp3.bin"
};

static bool	k2_mp3_loaded;      // the jump table at $0200 exists
static char	k2_mp3_status;

static __noinline void mp3_call_init(void)		{ __asm volatile { jsr 0x0200 } }
static __noinline void mp3_call_start(void)		{ __asm volatile { jsr 0x0203 } }
static __noinline void mp3_call_update(void)	{ __asm volatile { jsr 0x0206 } }
static __noinline void mp3_call_stop(void)		{ __asm volatile { jsr 0x0209 } }

bool init_mp3(void)
{
	if (!k2_sd_loaded)
		return false;
	far_write(0x0200ul, k2_mp3_module, sizeof(k2_mp3_module));
	k2_mp3_loaded = true;
	mp3_call_init();
	k2_mp3_status = bargs.b[1];
	return k2_mp3_status == 0;
}

bool stream_mp3(const char * name)
{
	if (!k2_mp3_loaded)
		return false;
	stop_mp3();
	if (!open_file(name))
		return false;
	mp3_call_start();
	k2_mp3_status = bargs.b[1];
	return bargs.b[0] != 0;
}

bool mp3_update(void)
{
	if (!k2_mp3_loaded)
		return false;
	mp3_call_update();
	k2_mp3_status = bargs.b[1];
	return bargs.b[0] != 0;
}

void stop_mp3(void)
{
	if (!k2_mp3_loaded)
		return;
	mp3_call_stop();
	k2_mp3_status = bargs.b[1];
}

char mp3_error(void)
{
	return k2_mp3_status;
}

// ---- Keyboards and joysticks. Matrix layout and protocols from Wiznet2x's
// kb.asm and kb_ps2.asm and Core2Test's input drivers. Built-in keyboard: while STATUS bit 0 is clear, 16 reads
// give 8 pairs of row header and key bits. Down and Right are bit 0 of the
// headers of rows 0 and 6.

#define KEY_DATA	0xf01dc0ul
#define KEY_STATUS	0xf01dc1ul
#define PS2_CTRL	0xf01640ul  // bit 4 clears the keyboard FIFO
#define PS2_DATA	0xf01642ul
#define PS2_STATUS	0xf01644ul  // bit 0: keyboard FIFO empty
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

void init_input(void)
{
	init_flat_mem();
	far_poke(JOY_PORT0 + 2, 0);     // both joystick ports are inputs
	far_poke(JOY_PORT0 + 3, 0);
	char	ctrl = far_peek(PS2_CTRL) & 0xef;
	far_poke(PS2_CTRL, ctrl | 0x10);
	far_poke(PS2_CTRL, ctrl);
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

	// Bounded, so a faulty keyboard cannot hang the program.
	for (char n = 0; n < 32 && !(far_peek(PS2_STATUS) & 1); n++)
		ps2_code(far_peek(PS2_DATA));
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

// ---- Bitmap graphics. Registers and geometry from Core2Test's gfx.asm, DMA
// from its dma_probe test: fills of any size are right, long copies are not.

#define VKY_CTRL0	0xf01000ul
#define VKY_CTRL1	0xf01001ul
#define VKY_LAYERS	0xf01002ul
#define VKY_BORDER	0xf01004ul
#define VKY_BACK	0xf0100dul  // background: B, G, R
#define VKY_BITMAP0	0xf01100ul
#define VKY_MAPS	0xf01200ul
#define VKY_SETS	0xf01280ul
#define VKY_MEMTEXT	0xf01300ul
#define VKY_SPRITES	0xf01900ul
#define VKY_CLUT0	0xf03000ul
#define DMA_REG		0xf01f00ul

#define PICTURE_SIZE	(1024ul + 76800ul)

__noinline void set_palette(char color, char r, char g, char b)
{
	far_t	at = VKY_CLUT0 + 4 * (unsigned)color;
	far_poke(at, b);
	far_poke(at + 1, g);
	far_poke(at + 2, r);
	far_poke(at + 3, 0);
	if (color == 0)                 // 0 is transparent: the background shows
	{
		far_poke(VKY_BACK, b);
		far_poke(VKY_BACK + 1, g);
		far_poke(VKY_BACK + 2, r);
	}
}

__noinline void show_bitmap(void)
{
	far_poke(VKY_BORDER, 0);
	far_poke(VKY_LAYERS, 0x54);     // front to back: maps 0 and 1, bitmap 0
	far_poke(VKY_LAYERS + 1, 0);
	far_poke(VKY_BITMAP0 + 1, (char)K2_BITMAP);
	far_poke(VKY_BITMAP0 + 2, (char)(K2_BITMAP >> 8));
	far_poke(VKY_BITMAP0 + 3, (char)(K2_BITMAP >> 16));
	far_poke(VKY_BITMAP0, 1);
	far_poke(VKY_MEMTEXT, 0);
	far_poke(VKY_CTRL1, far_peek(VKY_CTRL1) & 0x3e);    // 60 Hz, no memory text
	far_poke(VKY_CTRL0, 0x3c);      // graphics, bitmap, tiles, sprites
}

__noinline void show_text(void)
{
	far_poke(VKY_CTRL1, (far_peek(VKY_CTRL1) & 0xfe) | 0xc0);
	far_poke(VKY_CTRL0, 0x01);
	far_poke(VKY_MEMTEXT, 1);
}

__noinline void init_bitmap(void)
{
	static const char	names[10][3] = {
		{0, 0, 0}, {0, 255, 255}, {255, 128, 0}, {255, 255, 255}, {255, 0, 0},
		{0, 255, 0}, {255, 255, 0}, {0, 0, 255}, {128, 128, 128}, {8, 24, 48}
	};

	init_flat_mem();
	for (char i = 0; i < 64; i++)   // sprites left on by an earlier program
		sprite_hide(i);
	tilemap_hide(0);
	tilemap_hide(1);
	far_poke(VKY_MAPS + 24, 0);     // the third map, not used here

	for (char i = 0; i < 10; i++)
		set_palette(i, names[i][0], names[i][1], names[i][2]);
	for (char i = 10; i < 16; i++)
		set_palette(i, 0, 0, 0);
	char	c = 16;
	for (char r = 0; r < 6; r++)
		for (char g = 0; g < 6; g++)
			for (char b = 0; b < 6; b++)
				set_palette(c++, r * 51, g * 51, b * 51);
	for (char i = 0; i < 24; i++)
	{
		char	v = 8 + 10 * i;
		set_palette(K2_GRAY(i), v, v, v);
	}

	bitmap_clear(0);
	show_bitmap();
}

static far_t bitmap_at(int x, int y)
{
	// 320 * y as 256 * y + 64 * y, much faster than a 32-bit multiply
	return K2_BITMAP + ((unsigned long)(unsigned)y << 8) + (((unsigned)y << 6) + (unsigned)x);
}

// The engine only runs during vertical blank, so this takes up to a frame.
static __noinline void dma_box(far_t at, unsigned w, unsigned h, char color)
{
	far_poke(DMA_REG, 0x07);        // enable, 2D, fill
	far_poke(DMA_REG + 1, color);
	far_poke(DMA_REG + 8, (char)at);
	far_poke(DMA_REG + 9, (char)(at >> 8));
	far_poke(DMA_REG + 10, (char)(at >> 16));
	far_poke(DMA_REG + 12, (char)w);
	far_poke(DMA_REG + 13, (char)(w >> 8));
	far_poke(DMA_REG + 14, (char)h);
	far_poke(DMA_REG + 15, (char)(h >> 8));
	far_poke(DMA_REG + 18, (char)320);
	far_poke(DMA_REG + 19, 320 >> 8);
	far_poke(DMA_REG, 0x87);        // start
	while (far_peek(DMA_REG + 1) & 0x80)
		;
	far_poke(DMA_REG, 0);
}

__noinline void bitmap_clear(char color)
{
	dma_box(K2_BITMAP, K2_WIDTH, K2_HEIGHT, color);
}

__noinline void bitmap_pixel(int x, int y, char color)
{
	if ((unsigned)x < K2_WIDTH && (unsigned)y < K2_HEIGHT)
		far_poke(bitmap_at(x, y), color);
}

__noinline char bitmap_get(int x, int y)
{
	if ((unsigned)x < K2_WIDTH && (unsigned)y < K2_HEIGHT)
		return far_peek(bitmap_at(x, y));
	return 0;
}

__noinline void bitmap_box(int x, int y, int w, int h, char color)
{
	if (x < 0)
	{
		w += x;
		x = 0;
	}
	if (y < 0)
	{
		h += y;
		y = 0;
	}
	if (w <= 0 || h <= 0 || x >= K2_WIDTH || y >= K2_HEIGHT)
		return;
	if (w > K2_WIDTH - x)
		w = K2_WIDTH - x;
	if (h > K2_HEIGHT - y)
		h = K2_HEIGHT - y;

	far_t	at = bitmap_at(x, y);
	if ((unsigned long)(unsigned)w * (unsigned)h >= 4000)   // worth waiting for DMA
		dma_box(at, w, h, color);
	else
		for (int i = 0; i < h; i++)
		{
			far_fill(at, color, w);
			at += K2_WIDTH;
		}
}

__noinline void bitmap_frame(int x, int y, int w, int h, char color)
{
	if (w <= 0 || h <= 0)
		return;
	bitmap_box(x, y, w, 1, color);
	bitmap_box(x, y + h - 1, w, 1, color);
	bitmap_box(x, y, 1, h, color);
	bitmap_box(x + w - 1, y, 1, h, color);
}

__noinline void bitmap_line(int x0, int y0, int x1, int y1, char color)
{
	int		dx = x1 - x0, dy = y1 - y0, sx = 1, sy = 1;
	if (dx < 0)
	{
		dx = -dx;
		sx = -1;
	}
	if (dy < 0)
	{
		dy = -dy;
		sy = -1;
	}
	int		err = dx - dy;
	for (;;)
	{
		bitmap_pixel(x0, y0, color);
		if (x0 == x1 && y0 == y1)
			break;
		int		e = 2 * err;
		if (e > -dy)
		{
			err -= dy;
			x0 += sx;
		}
		if (e < dx)
		{
			err += dx;
			y0 += sy;
		}
	}
}

// ---- Sprites. The hardware's (0,0) is 32 pixels up and left of the bitmap's,
// for every size: measured by tests/spritetest.c. Core2Test's 24 is against tiles.

struct K2Sprite
{
	char	ctrl, addr[3];          // as in the hardware
	int		x, y;
	char	size;
	bool	shown;
};

static K2Sprite k2_sprites[64];

static __noinline void sprite_update(char n)
{
	K2Sprite	*	s = k2_sprites + (n & 63);
	int				size = s->size;
	char			reg[8];

	bool	on = s->shown && s->x > -size && s->y > -size &&
		s->x < K2_WIDTH && s->y < K2_HEIGHT;
	unsigned	x = s->x + 32, y = s->y + 32;
	reg[0] = on ? s->ctrl : 0;
	reg[1] = s->addr[0];
	reg[2] = s->addr[1];
	reg[3] = s->addr[2];
	reg[4] = (char)x;
	reg[5] = (char)(x >> 8);
	reg[6] = (char)y;
	reg[7] = (char)(y >> 8);
	if (on)
		far_write(VKY_SPRITES + 8 * (unsigned)(n & 63), reg, 8);
	else
		far_poke(VKY_SPRITES + 8 * (unsigned)(n & 63), 0);
}

__noinline void sprite_image(char n, far_t pixels, char size)
{
	K2Sprite	*	s = k2_sprites + (n & 63);
	s->ctrl = (char)((32 - size) << 2) | 1;     // 32, 24, 16, 8 are 0 to 3 in bits 5-6
	s->addr[0] = (char)pixels;
	s->addr[1] = (char)(pixels >> 8);
	s->addr[2] = (char)(pixels >> 16);
	s->size = size;
	sprite_update(n);
}

__noinline void sprite_move(char n, int x, int y)
{
	K2Sprite	*	s = k2_sprites + (n & 63);
	s->x = x;
	s->y = y;
	sprite_update(n);
}

__noinline void sprite_show(char n)
{
	k2_sprites[n & 63].shown = true;
	sprite_update(n);
}

__noinline void sprite_hide(char n)
{
	k2_sprites[n & 63].shown = false;
	sprite_update(n);
}

__noinline bool sprites_touch(char a, char b)
{
	K2Sprite	*	s = k2_sprites + (a & 63), * t = k2_sprites + (b & 63);
	return s->shown && t->shown &&
		s->x < t->x + t->size && t->x < s->x + s->size &&
		s->y < t->y + t->size && t->y < s->y + s->size;
}

// ---- Tile maps. The hardware shows map pixel (8, 0) at the top left of the
// bitmap, so it is told that the map starts one column earlier. Measured by
// tests/tiletest.c.

struct K2Map
{
	far_t	cells;
	int		w, h;
};

static K2Map k2_maps[2];

__noinline void tile_set(char set, far_t pixels)
{
	far_t	reg = VKY_SETS + 4 * (set & 7);
	far_poke(reg, (char)pixels);
	far_poke(reg + 1, (char)(pixels >> 8));
	far_poke(reg + 2, (char)(pixels >> 16));
	far_poke(reg + 3, 0);
}

__noinline void tilemap_hide(char map)
{
	far_poke(VKY_MAPS + 12 * (map & 1), 0);
}

__noinline void tilemap_scroll(char map, int x, int y)
{
	char	reg[4];
	reg[0] = (char)((x & 0x78) << 1) | (x & 7);
	reg[1] = (char)(x >> 7);
	reg[2] = (char)((y & 0x78) << 1) | (y & 7);
	reg[3] = (char)(y >> 7);
	far_write(VKY_MAPS + 12 * (map & 1) + 8, reg, 4);
}

__noinline void tilemap_show(char map, far_t cells, int w, int h)
{
	K2Map	*	m = k2_maps + (map & 1);
	m->cells = cells;
	m->w = w;
	m->h = h;

	far_t	start = cells - 2;
	char	reg[8];
	reg[0] = 0x11;                  // 8 x 8 tiles, enable
	reg[1] = (char)start;
	reg[2] = (char)(start >> 8);
	reg[3] = (char)(start >> 16);
	reg[4] = (char)w;
	reg[5] = 0;
	reg[6] = (char)h;
	reg[7] = 0;
	tilemap_scroll(map, 0, 0);
	far_write(VKY_MAPS + 12 * (map & 1), reg, 8);
}

static far_t tilemap_at(char map, int x, int y)
{
	K2Map	*	m = k2_maps + (map & 1);
	if ((unsigned)x >= (unsigned)m->w || (unsigned)y >= (unsigned)m->h)
		return 0;
	return m->cells + 2ul * ((unsigned)y * (unsigned)m->w + (unsigned)x);
}

__noinline void tilemap_put(char map, int x, int y, unsigned cell)
{
	far_t	at = tilemap_at(map, x, y);
	if (at)
		far_write(at, &cell, 2);
}

__noinline unsigned tilemap_get(char map, int x, int y)
{
	unsigned	cell = 0;
	far_t		at = tilemap_at(map, x, y);
	if (at)
		far_read(&cell, at, 2);
	return cell;
}

__noinline void tilemap_fill(char map, unsigned cell)
{
	K2Map	*	m = k2_maps + (map & 1);
	unsigned	row[64];
	for (char i = 0; i < 64; i++)
		row[i] = cell;
	unsigned	left = (unsigned)m->w * (unsigned)m->h;
	far_t		at = m->cells;
	while (left)
	{
		unsigned	n = left < 64 ? left : 64;
		far_write(at, row, 2 * n);
		at += 128;
		left -= n;
	}
}

// ---- PSG: works like an SN76489 at 3.58 MHz. $D608 feeds left and right.

#define PSG_BOTH	0xf01608ul
#define CODEC		0xf01620ul

static const K2Note	*	psg_notes[4];
static char				psg_left[4];

__noinline void psg_tone(char voice, unsigned hz, char volume)
{
	char	reg = 0x80 | (voice & 3) << 5;
	if (volume)
	{
		if ((voice & 3) == 3)
			far_poke(PSG_BOTH, reg | (hz & 7));
		else
		{
			unsigned	n = hz < 110 ? 1016 : (unsigned)(111861ul / hz);
			far_poke(PSG_BOTH, reg | (n & 15));
			far_poke(PSG_BOTH, (char)(n >> 4));
		}
	}
	far_poke(PSG_BOTH, reg | 0x10 | (15 - (volume & 15)));
}

// Hear every sound source. init_mp3 does the same.
static __noinline void codec_open(void)
{
	far_poke(CODEC, 0x1f);
	far_poke(CODEC + 1, 0x2a);
	far_poke(CODEC + 2, 1);
	for (char i = 0; i < 255 && (far_peek(CODEC + 2) & 1); i++)
		;
}

__noinline void init_psg(void)
{
	init_flat_mem();
	codec_open();
	for (char i = 0; i < 4; i++)
	{
		psg_notes[i] = nullptr;
		psg_tone(i, 0, 0);
	}
}

static void psg_note(char voice)
{
	const K2Note	*	n = psg_notes[voice];
	if (n->frames)
	{
		psg_tone(voice, n->hz, n->volume);
		psg_left[voice] = n->frames;
	}
	else
	{
		psg_tone(voice, 0, 0);
		psg_notes[voice] = nullptr;
	}
}

__noinline void psg_play(char voice, const K2Note * notes)
{
	voice &= 3;
	psg_notes[voice] = notes;
	psg_note(voice);
}

__noinline void psg_update(void)
{
	for (char i = 0; i < 4; i++)
		if (psg_notes[i] && !--psg_left[i])
		{
			psg_notes[i]++;
			psg_note(i);
		}
}

// ---- SIDs. Their registers cannot be read back.

#define SID_LEFT	0xf01400ul      // the right one is $100 further on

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
	codec_open();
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
	codec_open();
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

__noinline bool load_picture(const char * name)
{
	if (!open_file(name))
		return false;
	bool	ok = false;
	if (file_size() != PICTURE_SIZE)
		k2_load_error = K2_FILE_NOT_PICTURE;
	else
	{
		char	first[4];               // B, G, R, 0
		if (read_file(first, 4) == 4)
		{
			set_palette(0, first[2], first[1], first[0]);
			ok = read_file_far(VKY_CLUT0 + 4, 1020) == 1020 &&
				read_file_far(K2_BITMAP, file_size() - 1024) == 76800ul;
		}
	}
	close_file();
	return ok;
}

void k2_reset(void)
{
	init_flat_mem();
	far_poke(VKY_MEMTEXT, 0);       // these two outlive a reset
	far_poke(VKY_CTRL1, 0);
	far_poke(VKY_CTRL0, 0x01);
	far_poke(0xf016a2ul, 0xde);
	far_poke(0xf016a3ul, 0xad);
	far_poke(0xf016a0ul, 0x80);
	far_poke(0xf016a0ul, 0);
	k2_halt();
}

static char k2_buffer[512];

void k2_printf(const char * fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vsprintf(k2_buffer, fmt, args);
	va_end(args);
	text_print(k2_buffer);
}

void k2_puts(const char * str)
{
	text_print(str);
	text_char('\n');
}
