// File test: loads each file whole into flat RAM and again in odd-sized
// pieces, and prints its size and CRC-16 (CCITT, initial value $FFFF).
// Compare with tests/crc16.py. Only reads the card.
#include <k2.h>

#define FAR_AT	0x07fff9ul      // makes even a small file cross a bank

static char		buf[512];
static unsigned	crc, table[256];

static void make_table(void)
{
	for (unsigned i = 0; i < 256; i++)
	{
		unsigned	c = i << 8;
		for (char b = 0; b < 8; b++)
			c = (c & 0x8000) ? (c << 1) ^ 0x1021 : c << 1;
		table[i] = c;
	}
}

static void add(unsigned n)
{
	for (unsigned i = 0; i < n; i++)
		crc = (crc << 8) ^ table[(char)(crc >> 8) ^ buf[i]];
}

static void test(const char * name)
{
	if (!load_file(name, FAR_AT, 0x80000ul))
	{
		printf("%s: error %d\n", name, file_error());
		return;
	}
	unsigned long	size = file_size(), at = 0;

	crc = 0xffff;
	while (at < size)
	{
		unsigned	n = size - at > 512 ? 512 : (unsigned)(size - at);
		far_read(buf, FAR_AT + at, n);
		add(n);
		at += n;
	}
	unsigned	whole = crc;

	crc = 0xffff;
	at = 0;
	open_file(name);
	for (;;)
	{
		unsigned	n = read_file(buf, 333);
		add(n);
		at += n;
		if (n < 333)
			break;
	}
	bool	ok = at == size && crc == whole && read_file(buf, 9) == 0 && !file_error();
	close_file();
	printf("%s: %lu bytes, crc %04x %s\n", name, size, whole, ok ? "ok" : "BAD PIECES");
}

int main(void)
{
	init_text();
	text_goto(0, 4);
	printf("before init: %d %d\n", open_file("wiznet.pgz"), file_error());
	if (!init_sd())
	{
		printf("init_sd failed: error %02x\n", file_error());
		return 0;
	}
	puts("card ready");
#ifdef K2_FILE_FAR
	// The module was started from there. From now on that memory is for the program.
	far_t	block = sram_alloc(0x4000);
	far_fill(block, 0xdb, 0x4000);
	printf("block at %lx\n", block);
#endif
	make_table();

	test("wiznet.pgz");
	test("POLLINATOR.PGZ");
	test("rudolph.blob");
	test("sam2695_blob_play.pgz");
	test("k2coremgr.pgz");
	test("empty.k2t");
	test("one.k2t");
	test("missing.xyz");
	test("Media");		// a directory

	bool	r = load_file("wiznet.pgz", FAR_AT, 100);
	printf("too big: %d %d\n", r, file_error());
	unsigned	n = read_file(buf, 10);
	printf("not open: %u %d\n", n, file_error());
	puts("FILETEST DONE");
	return 0;
}
