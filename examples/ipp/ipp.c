// Text, colours and the bitmap on a network printer that knows IPP: most inkjets and
// lasers made since about 2015. The K2 must already have joined Wi-Fi, for example with
// examples/printer. Every run prints one page.
#include <k2.h>

#ifndef PRINTER
#define PRINTER	"192.168.1.100"         // or "address:port"
#endif

static void draw(void)
{
	init_bitmap();
	bitmap_clear(K2_WHITE);
	bitmap_frame(0, 0, K2_WIDTH, K2_HEIGHT, K2_BLACK);
	for (char i = 0; i < 24; i++)           // greys
		bitmap_box(16 + 12 * i, 12, 12, 24, K2_GRAY(i));
	for (char i = 0; i < 10; i++)           // the named colours
		bitmap_box(20 + 28 * i, 44, 24, 24, i);
	for (char r = 0; r < 6; r++)            // all 216 others
		for (char g = 0; g < 6; g++)
			for (char b = 0; b < 6; b++)
				bitmap_box(16 + 48 * r + 8 * b, 80 + 8 * g, 8, 8, K2_RGB(r, g, b));
	for (int i = 0; i <= 90; i += 6)        // a fan of lines
		bitmap_line(16, 226 - i, 16 + 3 * i, 226, K2_RGB(5 - i / 18, 0, i / 18));
	show_text();
}

static void print(const char * ip)
{
	char	text[80];

	ipp_size(3);
	ipp_color(0, 0, 160);
	ipp_text("Hello World!\n");
	ipp_size(1);
	ipp_color(0, 0, 0);
	sprintf(text, "Printed by a Wildbits K2 at %s, over IPP.\n\n", ip);
	ipp_text(text);
	ipp_bitmap(6);
	ipp_text("\n");
	ipp_size(2);
	ipp_color(255, 0, 0);
	ipp_text("Red, ");
	ipp_text("twice as large\n");
	ipp_size(1);
	ipp_color(0, 0, 0);
	ipp_text("12345678901234567890123456789012345678901234567890123456789012345678901234567890"
		"This is on the next line: there are 80 columns.\n");
}

int main(void)
{
	static const char * const	errors[] = {
		"", "WI-FI, OR NOTHING ANSWERS THERE", "NO ANSWER", "NOT AN IPP PRINTER",
		"IT DOES NOT TAKE PWG RASTER", "THE PRINTER REFUSED THE JOB"
	};
	char	ip[16];

	init_text();
	puts("K2 AND AN IPP PRINTER\n");
	if (!init_wifi() || !wifi_address(ip, 10))
		printf("NO NETWORK: ERROR %d, %s\n", wifi_error(), wifi_reply());
	else
	{
		draw();
		printf("ASKING %s...\n", PRINTER);
		unsigned	start = frame_count();
		if (ipp_open(PRINTER, true))
		{
			puts("PRINTING...");
			print(ip);
			ipp_close();
		}
		if (ipp_error())
			printf("FAILED: %s\nSTATUS $%x, WI-FI ERROR %d, %s\n", errors[ipp_error()], ipp_status(),
				wifi_error(), wifi_reply());
		else
			printf("DONE IN %u SECONDS\n", (frame_count() - start) / 60);
	}
	for (;;)
		wait_frame();
	return 0;
}
