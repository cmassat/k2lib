// The core: driver, flat memory, I/O, text, time. See k2_*.c for the rest.
#include "k2_internal.h"

#pragma data(k2drv)
__export const char k2_driver[] = {
#embed "k2drv.bin"
};
#pragma data(data)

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

__noinline void far_copy(far_t dst, far_t src, unsigned long len)
{
	while (len)
	{
		// As far as the nearer bank end. All counts are one less than the
		// length, so that a whole bank fits in 16 bits.
		unsigned	to = (unsigned)dst, from = (unsigned)src;
		unsigned	last = ~(to > from ? to : from);
		if (len - 1 < last)
			last = (unsigned)(len - 1);

		margs.dst = to;
		margs.dst_bank = (char)(dst >> 16);
		margs.src = from;
		margs.src_bank = (char)(src >> 16);
		margs.last = last;
		__asm volatile { jsr 0x2036 }

		unsigned long	done = (unsigned long)last + 1;
		dst += done;
		src += done;
		len -= done;
	}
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

#define CODEC		0xf01620ul

// Hear every sound source. init_mp3 does the same.
__noinline void k2_codec_open(void)
{
	far_poke(CODEC, 0x1f);
	far_poke(CODEC + 1, 0x2a);
	far_poke(CODEC + 2, 1);
	for (char i = 0; i < 255 && (far_peek(CODEC + 2) & 1); i++)
		;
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
