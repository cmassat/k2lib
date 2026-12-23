// SD card files, through the FAT32 driver in src/fat.
#include "k2_internal.h"

// Linked only into programs that call init_sd().
static const char k2_file_module[] = {
#embed "k2file.bin"
};

bool		k2_sd_loaded;       // the jump table at $C000 exists
char		k2_load_error;
bool		k2_writing;

static __noinline void sd_start(void)	{ __asm volatile { jsr 0xc000 } }

bool init_sd(void)
{
	init_flat_mem();
	k2_load_error = 0;
	k2_writing = false;
	far_write(0xc000ul, k2_file_module, sizeof(k2_file_module));
	k2_sd_loaded = true;
	sd_start();
	return bargs.b[0] == 0;
}

__noinline bool open_file(const char * name)
{
	k2_load_error = k2_writing ? K2_FILE_BUSY : 0;
	if (!k2_sd_loaded || k2_writing)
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
	return fargs.near | ((unsigned long)(bargs.b[5]) << 16);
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
