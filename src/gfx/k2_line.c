#include "k2_internal.h"

// ---- The line interrupt. The driver walks the list; see irq in k2drv.asm.

__noinline void line_write(K2Line * at, char line, far_t reg, const void * data, char len)
{
	at->row = 2 * line;
	at->reg = (unsigned)reg;
	at->data = data;
	at->len = len;
	at->half = 0;
}

__noinline void line_end(K2Line * at)
{
	at->row = -1;
}

__noinline void lines_show(const K2Line * list)
{
	fargs.addr = (unsigned)list;
	DRIVER_READS(list);
	__asm volatile { jsr 0x2039 }
}
