// k2lib self test. Prints one line per check; runs in the emulator or on a K2.
#include <k2.h>
#include <string.h>

static int	failed;

static void check(const char * name, bool ok)
{
	printf("%s %s\n", ok ? "ok  " : "BAD ", name);
	if (!ok)
		failed++;
}

static char	buf[700], back[700];

static bool roundtrip(far_t at, unsigned len)
{
	for (unsigned i = 0; i < 700; i++)
	{
		buf[i] = (char)(i * 7 + len);
		back[i] = 0xaa;
	}
	far_poke(at + len, 0x5a);
	far_write(at, buf + 1, len);
	far_read(back + 1, at, len);
	for (unsigned i = 0; i < len; i++)
		if (back[i + 1] != buf[i + 1] || (i % 97 == 0 && far_peek(at + i) != buf[i + 1]))
			return false;
	return back[0] == 0xaa && back[len + 1] == 0xaa && far_peek(at + len) == 0x5a;
}

// Bytes that differ from place to place, and between banks
static void pattern(far_t at, unsigned salt)
{
	for (unsigned i = 0; i < 600; i++)
		buf[i] = (char)(i * 7 + (i >> 8) + salt);
	far_write(at, buf, 600);
}

static bool same(far_t a, far_t b, unsigned len)
{
	far_read(buf, a, len);
	far_read(back, b, len);
	return !memcmp(buf, back, len);
}

static bool copied(far_t dst, far_t src, unsigned len)
{
	pattern(src, len);
	far_fill(dst - 1, 0xaa, len + 2);
	far_copy(dst, src, len);
	return (!len || same(dst, src, len)) && far_peek(dst - 1) == 0xaa && far_peek(dst + len) == 0xaa;
}

// $12345 bytes: the source changes bank after $FF00, the destination after $8000
static bool copied_long(void)
{
	const far_t		src = 0x0a0100ul, dst = 0x0c8000ul;
	const unsigned long	len = 0x12345ul;
	const unsigned long	at[5] = {0, 0x7f00, 0xfe00, 0x10000ul, 0x12345ul - 600};

	for (char i = 0; i < 5; i++)
		pattern(src + at[i], i * 31);
	far_poke(dst - 1, 0x5a);
	far_poke(dst + len, 0x5a);
	far_copy(dst, src, len);
	for (char i = 0; i < 5; i++)
		if (!same(dst + at[i], src + at[i], 600))
			return false;
	return far_peek(dst - 1) == 0x5a && far_peek(dst + len) == 0x5a;
}

static bool filled(far_t at, unsigned len)
{
	far_fill(at - 1, 0xaa, len + 2);
	far_fill(at, 0x33, len);
	for (unsigned i = 0; i < len; i++)
		if (far_peek(at + i) != 0x33)
			return false;
	return far_peek(at - 1) == 0xaa && far_peek(at + len) == 0xaa;
}

static int recurse(int n)
{
	return n ? recurse(n - 1) + n : 0;
}

int main(void)
{
	init_text();	// must bring up native mode and flat memory by itself
	init_native_mode();
	init_flat_mem();

	check("copy 0", roundtrip(0x040000ul, 0));
	check("copy 1", roundtrip(0x040000ul, 1));
	check("copy 2", roundtrip(0x040001ul, 2));
	check("copy 255", roundtrip(0x040003ul, 255));
	check("copy 256", roundtrip(0x040000ul, 256));
	check("copy 601 across a bank", roundtrip(0x04ff01ul, 601));

	// The compiler must not keep a stale copy across a driver call.
	char	local[4];
	local[0] = 1; local[1] = 2; local[2] = 3; local[3] = 4;
	far_write(0x060000ul, "WXYZ", 4);
	far_read(local, 0x060000ul, 4);
	check("local seen after far_read", local[0] == 'W' && local[3] == 'Z');
	local[0] = 'Q';
	far_write(0x060000ul, local, 4);
	check("local store seen by far_write", far_peek(0x060000ul) == 'Q');

	static char	stat[3];
	stat[0] = 5; stat[2] = 6;
	far_write(0x060010ul, stat, 3);
	stat[0] = 7;
	far_read(stat, 0x060010ul, 3);
	check("static seen after far_read", stat[0] == 5 && stat[2] == 6);

	int		number = 1000, sum = 0;
	far_poke(0x060020ul, 0x34); far_poke(0x060021ul, 0x12);
	for (char i = 0; i < 3; i++)
	{
		far_read(&number, 0x060020ul, 2);
		sum += number;
		number = 1;
	}
	check("int reloaded in a loop", sum == 0x1234 * 3);

	char	word[4];
	text_goto(70, 0);
	word[0] = 'a'; word[1] = 'b'; word[2] = 0;
	text_print(word);
	word[0] = 'c';
	text_print(word);
	bool	seen = far_peek(0x100000ul + 140) == 'a' && far_peek(0x100000ul + 144) == 'c';
	text_goto(0, 12);
	check("local string printed", seen);

	far_fill(0x07fff0ul, 0x33, 0x21);
	check("fill across a bank", far_peek(0x07fff0ul) == 0x33 &&
		far_peek(0x080010ul) == 0x33 && far_peek(0x080011ul) != 0x33);

	check("fill 0, 1, 2, 3, 256", filled(0x060101ul, 0) && filled(0x060101ul, 1) &&
		filled(0x060101ul, 2) && filled(0x060100ul, 3) && filled(0x060101ul, 256));

	check("far_copy, short", copied(0x090011ul, 0x0a0020ul, 0) && copied(0x090011ul, 0x0a0020ul, 1) &&
		copied(0x090011ul, 0x0a0020ul, 600) &&
		copied(0x08fffful, 0x0afffeul, 600) && copied(0x08fff0ul, 0x0afff0ul, 16));
	pattern(0x090003ul, 9);
	far_copy(0x0a0000ul, 0x090003ul, 600);
	far_copy(0x090000ul, 0x090003ul, 600);
	check("far_copy down over itself", same(0x090000ul, 0x0a0000ul, 600));
	check("far_copy, $12345 bytes", copied_long());

	io_write(0, 0xd00d, 0x42);
	check("io register", io_read(0, 0xd00d) == 0x42 && far_peek(0xf0100dul) == 0x42);
	check("io page 5 is the font", io_read(5, 0xc000 + 'A' * 8 + 1) == far_peek(0xf0a000ul + 'A' * 8 + 1));

	unsigned	f = frame_count();
	wait_frame(); wait_frame(); wait_frame();
	unsigned	d = frame_count() - f;
	check("frames advance", d >= 3 && d <= 5);

	check("recursion", recurse(150) == 11325);

	char	* p = (char *)malloc(1000);
	memset(p, 0x11, 1000);
	check("malloc", p && p[999] == 0x11);
	free(p);

	char	line[40];
	sprintf(line, "%d %ld %x %.3f", -123, 1234567890l, 0xbeef, 3.14159f);
	check(line, !strcmp(line, "-123 1234567890 beef 3.142") || !strcmp(line, "-123 1234567890 BEEF 3.142"));

	text_goto(79, 40); text_char('!'); text_char('W');
	check("line wrap", far_peek(0x100000ul + 41ul * 160) == 'W');

	text_goto(0, 58);
	text_color(K2_RED, K2_BLACK);
	text_print("row58\nrow59\nrow60\n");
	check("scroll text", far_peek(0x100000ul + 57ul * 160 + 8) == '9' && far_peek(0x100000ul + 56ul * 160 + 8) == '8');
	text_color(K2_WHITE, K2_NAVY);
	check("scroll colour", far_peek(0x105000ul + 56ul * 160) == K2_BLACK && far_peek(0x105001ul + 56ul * 160) == K2_RED);

	text_goto(200, 200);	// clamped, must not write outside the screen
	text_goto(0, 24);		// a blank area, clear of the check list
	if (failed)
		printf("SELFTEST FAILED: %d   \n", failed);
	else
		printf("SELFTEST PASSED\n");
	return 0;
}
