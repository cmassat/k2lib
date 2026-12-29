// The IPP calls against the made-up printers in run_emu.py. tests/checkipp.py looks at
// what they were sent. PART 1: what can go wrong; 2: colour; 3: grey, at 600 per inch.
#include <k2.h>
#include <string.h>

#ifndef PART
#define PART	1
#endif

static bool	passed = true;

static void check(const char * what, bool ok)
{
	printf("%s %s, at %u\n", ok ? "ok  " : "BAD ", what, frame_count());
	if (!ok)
	{
		printf("     error %d, status %x, wifi %d, %s\n", ipp_error(), ipp_status(), wifi_error(), wifi_reply());
		passed = false;
	}
}

int main(void)
{
	init_text();
	init_bitmap();
	bitmap_clear(K2_RED);
	bitmap_box(0, 0, 160, 120, K2_CYAN);
	show_text();
	check("wi-fi", init_wifi());

#if PART == 1
	check("nobody there", !ipp_open("192.168.1.99", true) && ipp_error() == K2_IPP_WIFI && wifi_error() == K2_WIFI_REFUSED);
	check("nothing prints after that", !ipp_text("x\n") && !ipp_close());
	check("no PWG raster", !ipp_open("192.168.1.104:8631", true) && ipp_error() == K2_IPP_FORMAT);
	check("not IPP", !ipp_open("192.168.1.105", true) && ipp_error() == K2_IPP_NOT_IPP && ipp_status() == 404);
	check("nothing to print", ipp_open("192.168.1.103", true) && ipp_close());
	check("busy: asked", ipp_open("192.168.1.103", true));
	ipp_text("busy");
	check("busy: refused", !ipp_close() && ipp_error() == K2_IPP_REFUSED && ipp_status() == 0x0507);

#elif PART == 2
	check("colour: asked", ipp_open("192.168.1.101", true));
	ipp_size(2);
	ipp_color(255, 0, 0);
	ipp_text("AB\n");
	ipp_size(1);
	ipp_color(0, 0, 0);
	ipp_text("\n");
	check("colour: bitmap", ipp_bitmap(2));
	check("colour: page 2", ipp_text("\fpage 2"));
	check("colour: printed", ipp_close());

#else
	check("grey: asked", ipp_open("192.168.1.102", true));
	ipp_color(255, 0, 0);
	for (char i = 0; i < 81; i++)
		ipp_text("#");
	check("grey: printed", ipp_close());
#endif
	puts(passed ? "IPPTEST PASSED" : "IPPTEST FAILED");
	return 0;
}
