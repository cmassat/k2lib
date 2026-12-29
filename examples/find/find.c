// Find the printers on the network, pick one with a number key, and print a page on it.
// No addresses to type. The K2 must already have joined Wi-Fi, for example with
// examples/printer. Printers made since about 2015 will do: see ipp_find() in k2.h.
#include <k2.h>

#define MAX_PRINTERS	8

static K2Printer	list[MAX_PRINTERS];     // static: it is 600 bytes, too much for the stack

static char wait_key(void)
{
	char	c;
	do
	{
		wait_frame();
		input_update();
		c = key_get();
	}
	while (!c);
	return c;
}

static char search(void)                    // returns how many there are
{
	text_clear();
	text_goto(0, 0);
	puts("PRINTERS ON THIS NETWORK\n");
	puts("LOOKING, FOR ABOUT 6 SECONDS...\n");

	char	n = ipp_find(list, MAX_PRINTERS);
	for (char i = 0; i < n; i++)
		printf("%d  %s\n   %s, %s\n", i + 1, list[i].name, list[i].address,
			list[i].color ? "COLOUR" : "BLACK AND WHITE");

	if (ipp_error())
		printf("THE SEARCH FAILED: WI-FI ERROR %d\n", wifi_error());
	else if (!n)
		puts("NONE ANSWERED. IS THE PRINTER ON, AND ON THIS NETWORK?");
	if (n)
		puts("\nNUMBER: PRINT A PAGE ON IT");
	puts("R: LOOK AGAIN\n");
	return n;
}

static void print(const K2Printer * p)
{
	printf("PRINTING ON %s...\n", p->name);
	if (ipp_open(p->address, p->color))     // the address is ready for ipp_open()
	{
		ipp_size(3);
		ipp_text("Hello from the K2!\n\n");
		ipp_size(1);
		ipp_text("This printer is ");
		ipp_text(p->name);
		ipp_text(",\nat ");
		ipp_text(p->address);
		ipp_text(". The K2 found it by itself.\n\n");
		if (p->color)
		{
			ipp_size(2);
			ipp_color(200, 0, 0);
			ipp_text("It prints red,\n");
			ipp_color(0, 140, 0);
			ipp_text("green\n");
			ipp_color(0, 0, 200);
			ipp_text("and blue.\n");
		}
		ipp_close();                        // always, after ipp_open() was true
	}
	if (ipp_error())
		printf("FAILED: ERROR %d, STATUS $%x\n", ipp_error(), ipp_status());
	else
		puts("DONE: THE PRINTER HAS THE PAGE");
}

int main(void)
{
	char	ip[16];

	init_text();
	init_input();
	if (!init_wifi() || !wifi_address(ip, 10))
	{
		printf("NOT ON A NETWORK: WI-FI ERROR %d\nJOIN ONE WITH EXAMPLES/PRINTER FIRST\n", wifi_error());
		for (;;)
			wait_frame();
	}

	char	n = search();
	for (;;)
	{
		char	c = wait_key();
		if (c == 'r' || c == 'R')
			n = search();
		else if (c >= '1' && c < '1' + n)
			print(&list[c - '1']);
	}
	return 0;
}
