#include "k2_internal.h"

// The entire file is pixel data, starting at byte zero.
static Bitmap read_image(void)
{
	unsigned long bytes = file_size();
	if (bytes != 64000ul && bytes != K2_BITMAP_BYTES)
	{
		k2_load_error = K2_FILE_NOT_PICTURE;
		return 0;
	}

	Bitmap image = sram_alloc(bytes);
	if (!image)
	{
		k2_load_error = K2_FILE_NO_MEMORY;
		return 0;
	}
	if (read_file_far(image, bytes) != bytes)
	{
		char err = file_error();
		bitmap_free(image);
		k2_load_error = err ? err : K2_FILE_READ_ERROR;
		return 0;
	}
	return image;
}

bool bitmap_load(Bitmap * out, const char * name)
{
	if (!out)
		return false;
	*out = 0;
	if (!open_file(name))
		return false;
	*out = read_image();
	close_file();
	return *out != 0;
}
