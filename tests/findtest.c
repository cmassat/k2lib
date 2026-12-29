// Finding printers, with the made-up ones of tests/run_emu.py. On a K2 it lists real ones.
#include <k2.h>

int main(void)
{
	static K2Printer	list[8];
	char				ip[16];

	init_text();
	if (!init_wifi() || !wifi_address(ip, 10))
		printf("NO NETWORK: %s\n", wifi_reply());
	unsigned	start = frame_count();
	char		n = ipp_find(list, 8);
	printf("FOUND %u IN %u FRAMES, ERROR %u\n", (unsigned)n, frame_count() - start, (unsigned)ipp_error());
	for (char i = 0; i < n; i++)
		printf("%s, %s, %s\n", list[i].name, list[i].address, list[i].color ? "COLOUR" : "GREY");
	n = ipp_find(list, 1);
	printf("ONLY %u: %s\n", (unsigned)n, list[0].name);
	if (n && ipp_open(list[0].address, true))
		ipp_close();
	printf("OPEN: %u\nFINDTEST DONE\n", (unsigned)ipp_error());
	return 0;
}
