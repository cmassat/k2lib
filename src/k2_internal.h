// Shared by the k2*.c files. Programs include k2.h only.
#ifndef K2_INTERNAL_H
#define K2_INTERNAL_H

#include <k2.h>

// Argument block shared with src/k2drv.asm. Everything is volatile because
// the compiler cannot see the driver reading it.
struct K2FarArgs
{
	volatile unsigned	addr;
	volatile char		bank;
	volatile unsigned	near;
	volatile unsigned	len;
};

struct K2MoveArgs
{
	volatile unsigned	dst;
	volatile char		dst_bank;
	volatile unsigned	src;
	volatile char		src_bank;
	volatile unsigned	last;       // length - 1
};

struct K2ByteArgs
{
	volatile char		b[8];
};

#define fargs	(*(struct K2FarArgs *)0x00e0)
#define margs	(*(struct K2MoveArgs *)0x00e0)
#define bargs	(*(struct K2ByteArgs *)0x00e0)

// The compiler works out what a function reads and writes from its C code. A
// bare jsr looks like it touches nothing, and callers would then keep stale
// copies of variables, or never store them. One volatile access through the
// caller's pointer marks the function as reading or writing any memory.
#define DRIVER_READS(p)		(bargs.b[7] = *(const volatile char *)(p))
#define DRIVER_WRITES(p)	(*(volatile char *)(p) = *(volatile char *)(p))

extern bool	k2_sd_loaded;       // k2_file.c: the jump table at $C000 exists
// k2_input.c
#define MOUSE_CTRL	0xf016e0ul  // bit 0: show the pointer
#define MOUSE_X		0xf016e2ul  // 0-639
#define MOUSE_Y		0xf016e4ul  // 0-479
#define MOUSE_IMAGE	0xf00c00ul  // 16 x 16 greys, 0 is see-through
extern int	k2_mouse_x, k2_mouse_y;
extern char	k2_mouse_now, k2_mouse_new, k2_mouse_channel;
void k2_mouse_place(int x, int y);

extern char	k2_load_error;      // k2_file.c
extern bool	k2_writing;         // k2_file.c: between create_file and finish_file

// k2_wifi.c: "TCP" or "UDP". The tcp_ calls work on both; one tcp_send() is one packet.
bool k2_net_open(const char * kind, const char * host, unsigned port);

void k2_codec_open(void);       // k2.c: hear every sound source

// VICKY, for the bitmap, sprites and tile maps.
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

#endif
