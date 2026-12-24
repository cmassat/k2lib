#include "k2_internal.h"

// Keep CPU buffers above the text planes and out of the graphics asset area.
#define SRAM_START 0x108000ul
#define SRAM_END   0x200000ul
#define GFX_START (K2_BITMAP + K2_BITMAP_BYTES)
#define GFX_END   0x100000ul
#define MAX_BLOCKS 32

// Sorted live intervals. A gap is free, so removing a block automatically
// joins the free space on either side. No headers in the caller's data.
static far_t starts[MAX_BLOCKS], ends[MAX_BLOCKS];
static char count;

static __noinline far_t allocate(far_t at, far_t limit, unsigned long bytes)
{
	if (!bytes || count == MAX_BLOCKS)
		return 0;

	char i = 0;
	while (i < count && starts[i] < at)
		i++;
	while (i < count && starts[i] < limit && starts[i] - at < bytes)
		at = ends[i++];
	if (bytes > limit - at)
		return 0;

	init_flat_mem();
	for (char j = count; j > i; j--)
	{
		starts[j] = starts[j - 1];
		ends[j] = ends[j - 1];
	}
	starts[i] = at;
	ends[i] = at + bytes;
	count++;
	return at;
}

far_t sram_alloc(unsigned long bytes)
{
	return allocate(SRAM_START, SRAM_END, bytes);
}

far_t gfx_alloc(unsigned long bytes)
{
	// Keep each image on an 8 x 8 tile boundary.
	if (bytes > GFX_END - GFX_START)
		return 0;
	return allocate(GFX_START, GFX_END, (bytes + 63ul) & ~63ul);
}

static char find_block(far_t block)
{
	char i = 0;
	while (i < count && starts[i] != block)
		i++;
	return i;
}

__noinline void sram_free(far_t block)
{
	char i = find_block(block);
	if (i == count)
		return;
	count--;
	for (; i < count; i++)
	{
		starts[i] = starts[i + 1];
		ends[i] = ends[i + 1];
	}
}

far_t bitmap_alloc(void)
{
	return sram_alloc(K2_BITMAP_BYTES);
}

void bitmap_free(far_t block)
{
	sram_free(block);
}

static unsigned long block_size(far_t block)
{
	char i = find_block(block);
	return i < count ? ends[i] - block : 0;
}

bool bitmap_save(far_t block)
{
	if (block_size(block) < K2_BITMAP_BYTES)
		return false;
	far_copy(block, K2_BITMAP, K2_BITMAP_BYTES);
	return true;
}

bool bitmap_restore(far_t block)
{
	if (block_size(block) < K2_BITMAP_BYTES)
		return false;
	far_copy(K2_BITMAP, block, K2_BITMAP_BYTES);
	return true;
}

// The allocation size gives us the height without storing a header.
static unsigned long pixel_bytes(Bitmap image)
{
	unsigned long bytes = block_size(image);
	return bytes == 64000ul || bytes == K2_BITMAP_BYTES ? bytes : 0;
}

static far_t pixel_address(Bitmap image, int x, int y)
{
	if ((unsigned)x >= K2_WIDTH || (unsigned)y >= K2_HEIGHT)
		return 0;
	unsigned long bytes = pixel_bytes(image);
	unsigned long offset = ((unsigned long)(unsigned)y << 8) + (((unsigned)y << 6) + (unsigned)x);
	return offset < bytes ? image + offset : 0;
}

char bitmap_get_pixel(Bitmap image, int x, int y)
{
	far_t at = pixel_address(image, x, y);
	return at ? far_peek(at) : 0;
}

bool bitmap_set_pixel(Bitmap image, int x, int y, char color)
{
	far_t at = pixel_address(image, x, y);
	if (!at)
		return false;
	far_poke(at, color);
	return true;
}

bool bitmap_display(Bitmap image)
{
	unsigned long bytes = pixel_bytes(image);
	if (!bytes)
		return false;
	unsigned border = (unsigned)((K2_BITMAP_BYTES - bytes) / 2);
	if (border)
	{
		far_fill(K2_BITMAP, K2_BLACK, border);
		far_fill(K2_BITMAP + K2_BITMAP_BYTES - border, K2_BLACK, border);
	}
	far_copy(K2_BITMAP + border, image, bytes);
	return true;
}
