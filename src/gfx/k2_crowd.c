#include "k2_internal.h"

// ---- A sprite multiplexer on top of the line interrupt.
//
// Sorted by height, the sprites take the hardware sprites in turn, round and
// round. The first round is written in the vertical blank. After that a sprite
// must wait until the one before it in the same place has been drawn, and be
// written before its own first line. Neighbours share a write where they can.
//
// Times are raster rows, two to a line: 400 cycles each.

#define WRITES		96          // entries in a list
#define BATCH		16          // sprites in one write
#define MARGIN		3           // rows between the end of a write and its sprite
#define COST(n)		(2 + ((n) >> 2))    // rows, on the safe side: 60 cycles a sprite

// The sprites added so far: registers, height to sort by, and first free line
static char		c_ctrl[CROWD_MAX], c_a0[CROWD_MAX], c_a1[CROWD_MAX], c_a2[CROWD_MAX];
static char		c_x0[CROWD_MAX], c_x1[CROWD_MAX], c_y0[CROWD_MAX], c_y1[CROWD_MAX];
static char		c_end[CROWD_MAX], c_next[CROWD_MAX];
static char		c_head[K2_HEIGHT];  // first sprite + 1 at each height
static char		c_count;

static char		c_first, c_places = 64;
static char		c_busy[128];        // first free line of each place

// One pair is on the screen while the other is filled.
static K2Line	c_lines[2][WRITES + 1];
static char		c_regs[2][8 * CROWD_MAX];
static char		c_side;
static unsigned	c_shown;            // the frame of the last crowd_show()

static K2Line *	c_at;
static char		c_left;             // free entries
static const K2Line *	c_other;

__noinline void crowd_use(char first, char count)
{
	c_first = first;
	c_places = count;
}

__noinline bool crowd_add(int x, int y, far_t pixels, char size, char flip)
{
	unsigned	left = x + 32, top = y + 32;
	char		edge = 32 - size, n = c_count;
	if (left >= K2_WIDTH + 32 || top >= K2_HEIGHT + 32 || left <= edge || top <= edge)
		return true;                // nothing to see
	if (n == CROWD_MAX)
		return false;
	c_count = n + 1;

	c_ctrl[n] = (char)(edge << 2) | 1;
	c_a0[n] = (char)pixels;
	c_a1[n] = (char)(pixels >> 8);
	c_a2[n] = (char)(pixels >> 16);
	c_x0[n] = (char)left;
	c_x1[n] = (char)(left >> 8) | (flip & K2_FLIP_ACROSS ? 0x80 : 0);
	c_y0[n] = (char)top;
	c_y1[n] = (char)(top >> 8) | (flip & K2_FLIP_DOWN ? 0x80 : 0);

	char	line = y < 0 ? 0 : (char)y;
	int		end = y + size;
	c_end[n] = end > K2_HEIGHT ? K2_HEIGHT : (char)end;
	c_next[n] = c_head[line];
	c_head[line] = n + 1;
	return true;
}

static __noinline void crowd_write(unsigned row, char place, const char * regs, char count)
{
	K2Line *	at = c_at;
	at->row = row;
	at->reg = (unsigned)VKY_SPRITES + 8 * (unsigned)(place & 63);
	at->data = regs;
	at->len = 8 * count;
	at->half = place & 64;
	c_at = at + 1;
	c_left--;
}

// Copy the caller's writes up to this row. Returns how many.
static __noinline char crowd_others(int row)
{
	char	n = 0;
	while (c_other && c_other->row >= 0 && c_other->row <= row && c_left)
	{
		*c_at++ = *c_other++;
		c_left--;
		n++;
	}
	return n;
}

__noinline char crowd_show(const K2Line * lines)
{
	if (frame_count() == c_shown)   // the other side is still on the screen
		wait_frame();

	char		side = c_side ^ 1;
	char *		out = c_regs[side];
	char		place = c_first, last = c_first + c_places;
	bool		again = false;      // past the first round
	char		dropped = 0;

	// The write being collected
	char *		data = out;
	char		count = 0, from = place;
	unsigned	start = 0, limit = 0;
	unsigned	now = 0;            // when the one before it is done

	c_at = c_lines[side];
	c_left = WRITES;
	c_other = lines;

	for (char line = 0; line < K2_HEIGHT; line++)
	{
		char	n = c_head[line];
		if (!n)
			continue;
		c_head[line] = 0;
		do
		{
			n--;
			if (!again)
			{
				if (count == BATCH || (place & 63) == 0 && count)
				{
					crowd_write(0, from, data, count);
					data = out;
					from = place;
					count = 0;
				}
			}
			else
			{
				unsigned	free = 2 * (unsigned)c_busy[place];
				bool		join = false;
				if (count && count < BATCH && place != c_first && (place & 63))
				{
					unsigned	later = free > start ? free : start;
					if (later + COST(count + 1) <= limit)
					{
						start = later;
						join = true;
					}
				}
				if (!join)
				{
					if (count)
					{
						char	k = crowd_others(start);
						crowd_write(start, from, data, count);
						now = start + COST(count) + k;
						count = 0;
					}
					if (free < now)
						free = now;
					limit = 2 * (unsigned)line;
					limit = limit > MARGIN ? limit - MARGIN : 0;
					if (free + COST(1) > limit || c_left < 2)
					{
						dropped++;
						n = c_next[n];
						continue;
					}
					start = free;
					data = out;
					from = place;
				}
			}

			out[0] = c_ctrl[n];
			out[1] = c_a0[n];
			out[2] = c_a1[n];
			out[3] = c_a2[n];
			out[4] = c_x0[n];
			out[5] = c_x1[n];
			out[6] = c_y0[n];
			out[7] = c_y1[n];
			out += 8;
			count++;
			c_busy[place] = c_end[n];
			if (++place == last)
			{
				if (!again)
				{
					crowd_write(0, from, data, count);
					count = 0;
					again = true;
				}
				place = c_first;
			}
			n = c_next[n];
		} while (n);
	}

	if (!again)                     // turn off the places that are left
	{
		while (place != last)
		{
			if (count == BATCH || (place & 63) == 0 && count)
			{
				crowd_write(0, from, data, count);
				data = out;
				from = place;
				count = 0;
			}
			for (char i = 0; i < 8; i++)
				out[i] = 0;
			out += 8;
			count++;
			place++;
		}
	}
	if (count)
	{
		if (again)
			crowd_others(start);
		crowd_write(again ? start : 0, from, data, count);
	}
	crowd_others(0x7fff);
	line_end(c_at);
	c_count = 0;

	lines_show(c_lines[side]);
	c_side = side;
	c_shown = frame_count();
	return dropped;
}
