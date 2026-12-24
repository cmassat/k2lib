#include <k2.h>

int main(void)
{
	init_native_mode();
	init_flat_mem();
	init_text();

	text_color(K2_YELLOW, K2_NAVY);
	puts("HELLO, WILDBITS K2!");
	text_color(K2_WHITE, K2_NAVY);
	puts("C by oscar64, 65816 driver by k2lib\n");

	printf("Machine ID register $D6A7: $%02x\n", io_read(0, 0xd6a7));

	// Write past the 64 KB that ordinary C pointers can reach, read it back.
	static const char message[] = "This text went through allocated SRAM.";
	char copy[sizeof(message)];

	far_t buffer = sram_alloc(sizeof(message));
	if (!buffer)
		return 1;
	far_write(buffer, message, sizeof(message));
	far_read(copy, buffer, sizeof(message));
	sram_free(buffer);
	puts(copy);

	text_color(K2_GREEN, K2_NAVY);
	puts("\nThe seconds below come from the frame interrupt:");
	text_color(K2_WHITE, K2_NAVY);

	unsigned	seconds = 0, last = frame_count();
	for (;;)
	{
		text_goto(0, 10);
		printf("%u seconds", seconds);

		while (frame_count() - last < 60)
			wait_frame();
		last += 60;
		seconds++;
	}
}
