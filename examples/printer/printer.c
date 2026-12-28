// Wi-Fi and a network printer: join a network, then print text and a picture.
// The printer must know PCL and listen on port 9100, as most laser printers do.
#include <k2.h>
#include <string.h>

#ifndef PRINTER
#define PRINTER	"192.168.1.100"         // or "address:port"; A changes it
#endif

#define ESC		"\x1b"
#define UEL		ESC "%-12345X"          // start and end of a print job

static char	printer[40] = PRINTER;
static char	ssid[33], password[65], ip[16];

// ---- Printing: collect bytes, and send them 2 KB at a time.

static char		out[2048];
static unsigned	out_len;
static bool		out_ok;

static void flush(void)
{
	if (out_ok && out_len)
		out_ok = tcp_send(out, out_len);
	out_len = 0;
}

static void put(char c)
{
	out[out_len++] = c;
	if (out_len == sizeof(out))
		flush();
}

static void print(const char * s)
{
	while (*s)
		put(*s++);
}

// The bitmap at 150 dots per inch: 2 x 2 dots for a pixel, 4.3 inches wide. Greys
// become patterns of dots.
static const char bayer[4][4] = {
	{   8, 136,  40, 168 },
	{ 200,  72, 232, 104 },
	{  56, 184,  24, 152 },
	{ 248, 120, 216,  88 }
};

static char	light[256];
static char	pixels[K2_WIDTH];

static void print_bitmap(void)
{
	for (unsigned i = 0; i < 256; i++)      // brightness, from the palette: B, G, R
	{
		unsigned	at = 0xd000 + 4 * i;
		unsigned	sum = io_read(1, at) + 5 * io_read(1, at + 1) + 2 * io_read(1, at + 2);
		light[i] = sum >> 3;
	}

	print(ESC "*t150R" ESC "*r640S" ESC "*r1A" ESC "*b0M");
	for (unsigned y = 0; y < 2 * K2_HEIGHT && out_ok; y++)
	{
		if (!(y & 1))
			far_read(pixels, K2_BITMAP + (unsigned long)(y >> 1) * K2_WIDTH, K2_WIDTH);
		const char *	limit = bayer[y & 3];
		const char *	p = pixels;
		print(ESC "*b80W");
		for (char n = 0; n < 80; n++)
		{
			char	dots = 0;
			for (char x = 0; x < 4; x += 2)
			{
				char	a = light[*p++], b = light[*p++];
				dots <<= 4;
				if (a < limit[0]) dots |= 8;
				if (a < limit[1]) dots |= 4;
				if (b < limit[2]) dots |= 2;
				if (b < limit[3]) dots |= 1;
			}
			put(dots);
		}
	}
	print(ESC "*rC");
}

static void draw(void)
{
	init_bitmap();
	bitmap_clear(K2_WHITE);
	bitmap_frame(0, 0, 320, 240, K2_BLACK);
	for (char i = 0; i < 24; i++)           // greys
		bitmap_box(16 + 12 * i, 12, 12, 32, K2_GRAY(i));
	for (char i = 0; i < 10; i++)           // the named colours
	{
		bitmap_box(20 + 28 * i, 54, 24, 24, i);
		bitmap_frame(20 + 28 * i, 54, 24, 24, K2_BLACK);
	}
	for (int i = 0; i <= 120; i += 8)       // a fan of lines
	{
		bitmap_line(16, 224 - i, 16 + i, 224, K2_BLUE);
		bitmap_line(16 + i, 104, 136, 104 + i, K2_BLACK);
	}
	for (int y = -60; y <= 60; y++)         // a ball, lit from the top left
		for (int x = -60; x <= 60; x++)
		{
			int	r = x * x + y * y;
			if (r <= 3600)
			{
				int	dx = x + 20, dy = y + 20;
				char	shade = (dx * dx + dy * dy) / 340;
				bitmap_pixel(232 + x, 164 + y, K2_GRAY(23 - (shade > 20 ? 20 : shade)));
			}
		}
}

static char print_page(void)             // returns a K2WifiError
{
	char		host[40];
	unsigned	port = 9100;
	strcpy(host, printer);
	for (char i = 0; host[i]; i++)
		if (host[i] == ':')
		{
			host[i] = 0;
			port = atoi(host + i + 1);
			break;
		}

	printf("CONNECTING TO %s PORT %u...\n", host, port);
	bool	open = false;                   // a sleeping printer can miss the first try
	for (char attempt = 0; attempt < 3 && !open; attempt++)
		open = tcp_open(host, port);
	if (!open)
		return wifi_error();

	draw();
	out_len = 0;
	out_ok = true;
	print(UEL "@PJL\r\n@PJL ENTER LANGUAGE=PCL\r\n" ESC "E" ESC "&l0O" ESC "&a8L\r\n");
	print(ESC "(8U" ESC "(s1p36v0s3b4148T" "Hello World!\r\n\r\n");
	print(ESC "(8U" ESC "(s0p12h0s0b4099T" "Text and graphics from a Wildbits K2, with k2lib.\r\n\r\n");
	print_bitmap();
	print("\r\n\r\nNormal, " ESC "(s3B" "bold" ESC "(s0B" ", " ESC "&d0D" "underlined" ESC "&d@" ".\r\n");
	print("The K2's address is ");
	print(ip);
	print(".\r\n\f" ESC "E" UEL);
	flush();
	char	e = out_ok ? K2_WIFI_OK : wifi_error();
	tcp_close();                            // may fail: the printer can hang up first
	show_text();
	return e;
}

// ---- The menu.

static void type(const char * what, char * text, char size, bool hidden)
{
	char	n = 0;
	printf("%s: ", what);
	for (;;)
	{
		wait_frame();
		input_update();
		char	c = key_get();
		if (c == K2_CH_RETURN)
			break;
		if (c == K2_CH_BACKSPACE && n)
		{
			n--;
			text_goto(strlen(what) + 2 + n, 13);
			text_char(' ');
			text_goto(strlen(what) + 2 + n, 13);
		}
		else if (c >= ' ' && c < 127 && n < size - 1)
		{
			text[n++] = c;
			text_char(hidden ? '*' : c);
		}
	}
	text[n] = 0;
}

static const char * const errors[] = {
	"DONE", "THE NETWORK DID NOT ANSWER", "WRONG PASSWORD", "NO SUCH NETWORK", "JOINING FAILED",
	"NO REPLY FROM THE WI-FI MODULE", "REFUSED, OR NOTHING ANSWERS THERE", "NAME EMPTY OR TOO LONG"
};

static void menu(void)
{
	text_color(K2_WHITE, K2_NAVY);
	text_clear();
	text_goto(0, 0);
	puts("K2 WI-FI AND PRINTER\n");
	bool	on = wifi_network(ssid);
	wifi_address(ip, on ? 10 : 0);
	printf("NETWORK: %s\n", on ? ssid : "NONE");
	printf("ADDRESS: %s\n", *ip ? ip : "NONE");
	printf("PRINTER: %s\n\n", printer);
	puts("J  JOIN A NETWORK        L  LEAVE THE NETWORK");
	puts("R  RESET THE MODULE      F  LEAVE AND FORGET IT");
	puts("P  PRINT A PAGE          A  PRINTER'S ADDRESS");
	puts("S  STATUS                STOP  QUIT\n");
}

static void result(char e)
{
	text_color(e ? K2_RED : K2_GREEN, K2_NAVY);
	puts(errors[e]);
	if (e)
		printf("THE MODULE SAID: %s\n", wifi_reply());
	text_color(K2_WHITE, K2_NAVY);
	puts("PRESS A KEY");
	do
	{
		wait_frame();
		input_update();
	}
	while (!key_get());
}

int main(void)
{
	init_text();
	init_input();
	puts("LOOKING FOR THE WI-FI MODULE...");
	if (!init_wifi())
		result(wifi_error());
	menu();

	for (;;)
	{
		wait_frame();
		input_update();
		char	c = key_get() | 32;
		if (key_down(K2_KEY_STOP))
			k2_reset();
		text_goto(0, 12);
		if (c == 'j')
		{
			puts("");
			type("NAME", ssid, sizeof(ssid), false);
			text_goto(0, 13);
			for (char i = 0; i < 60; i++)
				text_char(' ');
			text_goto(0, 13);
			type("PASSWORD", password, sizeof(password), true);
			puts("\nJOINING...");
			wifi_join(ssid, password, true);
			result(wifi_error());
			memset(password, 0, sizeof(password));
		}
		else if (c == 'l' || c == 'f')
		{
			wifi_leave(c == 'f');
			result(wifi_error());
		}
		else if (c == 'r')
		{
			puts("RESETTING...");
			wifi_reset();
			result(wifi_error());
		}
		else if (c == 'p')
			result(print_page());
		else if (c == 'a')
		{
			puts("");
			type("ADDRESS", printer, sizeof(printer), false);
		}
		else if (c != 's')
			continue;
		menu();
	}
}
