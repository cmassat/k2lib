// Folders, and writing files. The card is read and written a sector at a time by
// src/fat/write.asm; what the sectors mean is worked out here.
//
// A file only appears, or changes, when finish_file() writes its folder entry, after
// all of its data. If the power goes before that, an old file of the same name is
// still whole, and the worst that is left is space that a disk check gives back.
#include "k2_internal.h"

#define NAME_MAX	52
#define NONE		0xfffffffful        // no sector
#define CHAIN_END	0x0ffffffful
#define DATE		0x5c21              // 2026-01-01: the clock is not read

// Inside src/fat/fat32.asm, from part_lba on
struct K2Volume
{
	volatile unsigned long	part, data, scratch, root, folder;
};

static volatile char	*	sec;        // the one sector buffer
static struct K2Volume	*	vol;
static unsigned long		cached;     // the sector in it, or NONE
static bool					dirty;      // it must be written back

static char				per_shift, per_clus, fats;
static bool				writable;
static unsigned long	fat, fat_len, clusters, info, next_free;
static long				freed;          // clusters, minus those taken

// find(): the name looked for, and what the folder holds
static char				want[NAME_MAX + 1], want_len;
static char				want83[11];     // its short form, if it is83
static bool				is83, only83;   // only83: needs no long name
static char				alias[11];      // its short name otherwise

static char				lname[NAME_MAX + 1];
static char				lstate, lnext;  // lstate 0: no long name, 1: good, 2: not usable
static unsigned long	lclus;          // where the long name starts
static char				lsect;
static unsigned			lat;

static bool				found, alias_used;
static char				digits;         // alias endings 1-8 in use, as bits
static unsigned long	found_sector, found_clus;
static unsigned			found_at;
static char				found_attr;

static unsigned long	at_clus;        // the walk through a folder
static char				at_sect;
static unsigned			sectors;

static unsigned long	slot_clus;      // free entries for a new name
static char				slot_sect, slots, need;
static unsigned			slot_at;

// The file being written
static unsigned long	first, last, size, sector;
static char				left;           // sectors in its last cluster
static bool				failed;

static __noinline void card_begin(void)		{ __asm volatile { jsr 0xc00f } }
static __noinline void sector_read(void)	{ __asm volatile { jsr 0xc012 } }
static __noinline void sector_write(void)	{ __asm volatile { jsr 0xc015 } }
static __noinline void folder_list(void)	{ __asm volatile { jsr 0xc018 } }

#define SECTOR_ARG	(*(volatile unsigned long *)0x00e0)

static bool fail(char error)
{
	k2_load_error = error;
	return false;
}

static __noinline bool put_sector(unsigned long n)
{
	SECTOR_ARG = n;
	sector_write();
	return bargs.b[0] == 0 || fail(K2_FILE_WRITE_ERROR);
}

static __noinline bool flush(void)
{
	if (!dirty)
		return true;
	dirty = false;
	if (!put_sector(cached))
		return false;
	if (fats == 2 && cached >= fat && cached < fat + fat_len)
		return put_sector(cached + fat_len);
	return true;
}

static __noinline bool get_sector(unsigned long n)
{
	if (n == cached)
		return true;
	if (!flush())
		return false;
	cached = NONE;
	SECTOR_ARG = n;
	sector_read();
	if (bargs.b[0])
		return fail(K2_FILE_READ_ERROR);
	cached = n;
	return true;
}

static __noinline unsigned get16(unsigned at)
{
	return sec[at] | ((unsigned)(sec[at + 1]) << 8);
}

static __noinline unsigned long get32(unsigned at)
{
	return get16(at) | ((unsigned long)(get16(at + 2)) << 16);
}

static __noinline void put16(unsigned at, unsigned v)
{
	sec[at] = (char)v;
	sec[at + 1] = (char)(v >> 8);
}

static __noinline void put32(unsigned at, unsigned long v)
{
	put16(at, (unsigned)v);
	put16(at + 2, (unsigned)(v >> 16));
}

// Take the card from whatever is using it
static bool begin(void)
{
	if (!k2_sd_loaded)
		return false;
	if (k2_writing)
		return fail(K2_FILE_BUSY);
	k2_load_error = 0;
	card_begin();
	if (bargs.b[0])
		return false;
	unsigned	at = bargs.b[2] | ((unsigned)(bargs.b[3]) << 8);
	sec = (volatile char *)at;
	at = bargs.b[4] | ((unsigned)(bargs.b[5]) << 8);
	vol = (struct K2Volume *)at;
	cached = NONE;
	dirty = false;
	fats = 0;
	return true;
}

static __noinline bool begin_volume(void)
{
	if (!begin() || !get_sector(vol->part))
		return false;
	per_clus = sec[0x0d];
	if (get16(0x0b) != 512 || !per_clus)
		return fail(K2_FILE_NOT_FAT32);
	per_shift = 0;
	for (char n = per_clus; n > 1; n >>= 1)
		per_shift++;
	fats = sec[0x10];
	fat = vol->part + get16(0x0e);
	fat_len = get32(0x24);
	// Only the plain layout, with the FAT and its copy both in use, is written to.
	writable = (fats == 1 || fats == 2) && !(sec[0x28] & 0x80) && !get16(0x11) && !get16(0x16) && !get16(0x2a);
	clusters = ((get32(0x20) - (vol->data - vol->part)) >> per_shift) + 2;
	if (clusters > fat_len << 7)
		clusters = fat_len << 7;
	info = get16(0x30);
	info = info == 0 || info == 0xffff ? 0 : vol->part + info;
	next_free = 2;
	freed = 0;
	return true;
}

static bool info_good(void)
{
	return get32(0) == 0x41615252ul && get32(484) == 0x61417272ul;
}

static __noinline bool begin_writing(void)
{
	if (!begin_volume())
		return false;
	if (!writable)
		return fail(K2_FILE_NOT_FAT32);
	if (info)
	{
		if (!get_sector(info))
			return false;
		if (!info_good())
			info = 0;
		else
		{
			next_free = get32(492);
			if (next_free < 2 || next_free >= clusters)
				next_free = 2;
		}
	}
	return true;
}

// Everything still to be written, and the count of free clusters
static __noinline bool end_writing(void)
{
	if (info && freed)
	{
		if (!get_sector(info))
			return false;
		unsigned long	n = get32(488);
		if (n != NONE)
		{
			n += (unsigned long)freed;
			put32(488, n < clusters ? n : NONE);
		}
		put32(492, next_free < clusters ? next_free : 2);
		dirty = true;
		freed = 0;
	}
	return flush();
}

static __noinline unsigned long first_sector(unsigned long clus)
{
	return vol->data + ((clus - 2) << per_shift);
}

// The FAT's entry for a cluster: its offset in the buffer, or 0xffff
static __noinline unsigned fat_entry(unsigned long clus)
{
	if (!get_sector(fat + (clus >> 7)))
		return 0xffff;
	return ((unsigned)clus & 127) << 2;
}

// The cluster after this one, 0 at the end. False: the card failed, or the chain is broken
static __noinline bool next_cluster(unsigned long * clus)
{
	unsigned	at = fat_entry(*clus);
	if (at == 0xffff)
		return false;
	unsigned long	n = get32(at) & 0x0ffffffful;
	if (n >= 0x0ffffff8ul)
		n = 0;
	else if (n < 2 || n >= clusters)
		return fail(K2_FILE_READ_ERROR);
	*clus = n;
	return true;
}

static __noinline bool set_fat(unsigned long clus, unsigned long value)
{
	unsigned	at = fat_entry(clus);
	if (at == 0xffff)
		return false;
	put32(at, value | ((unsigned long)(sec[at + 3] & 0xf0) << 24));
	dirty = true;
	return true;
}

// Take a free cluster, as the end of a chain. 0: none, or an error
static __noinline unsigned long take_cluster(void)
{
	unsigned long	n = next_free, todo = clusters - 2;

	while (todo)
	{
		if (n >= clusters)
			n = 2;
		unsigned	at = fat_entry(n);
		if (at == 0xffff)
			return 0;
		do
		{
			if (!(sec[at] | sec[at + 1] | sec[at + 2] | (sec[at + 3] & 0x0f)))
			{
				if (!set_fat(n, CHAIN_END))
					return 0;
				next_free = n + 1;
				freed--;
				return n;
			}
			at += 4;
			n++;
			todo--;
		} while (at < 512 && todo && n < clusters);
	}
	fail(K2_FILE_CARD_FULL);
	return 0;
}

static __noinline bool free_chain(unsigned long clus)
{
	while (clus >= 2 && clus < clusters)
	{
		unsigned	at = fat_entry(clus);
		if (at == 0xffff)
			return false;
		unsigned long	n = get32(at) & 0x0ffffffful;
		if (n == 0)
			break;
		if (!set_fat(clus, 0))
			return false;
		freed++;
		clus = n;
	}
	return true;
}

static char upper(char c)
{
	return c >= 'a' && c <= 'z' ? c - 32 : c;
}

static __noinline bool among(char c, const char * set)
{
	while (*set)
		if (*set++ == c)
			return true;
	return false;
}

// Allowed in a short name
static bool plain(char c)
{
	return c > ' ' && c < 127 && !among(c, "\"*+,./:;<=>?[\\]|");
}

// Set up find() for a name of 1 to NAME_MAX characters. False: too long, or empty
static __noinline bool want_name(const char * name)
{
	char	n = 0;
	while (name[n])
	{
		if (n == NAME_MAX)
			return false;
		want[n] = name[n];
		n++;
	}
	want[n] = 0;
	want_len = n;
	if (!n)
		return false;

	for (char i = 0; i < 11; i++)
		want83[i] = ' ';
	is83 = true;
	only83 = true;
	if (want[0] == '.' && (n == 1 || (n == 2 && want[1] == '.')))
	{
		want83[0] = '.';
		if (n == 2)
			want83[1] = '.';
		return true;
	}
	char	at = 0, end = 8;
	for (char i = 0; i < n; i++)
	{
		char	c = want[i];
		if (c == '.' && end == 8 && i > 0 && i + 1 < n)
		{
			at = 8;
			end = 11;
		}
		else if (at == end || !plain(c))
		{
			is83 = false;
			break;
		}
		else
		{
			if (c != upper(c))
				only83 = false;
			want83[at] = upper(c);
			at++;
		}
	}
	if (!is83)
		only83 = false;
	return true;
}

// Can a file be given this name?
static __noinline bool good_name(void)
{
	char	end = want[want_len - 1];
	if (want[0] == ' ' || end == ' ' || end == '.')
		return false;
	for (char i = 0; i < want_len; i++)
	{
		char	c = want[i];
		if (c < ' ' || c > 126 || among(c, "\"*/:<>?\\|"))
			return false;
	}
	return true;
}

// The short name that goes with a long one: two letters, four digits from the whole
// name, ~ and a number, as Windows does it for a folder full of similar names.
static __noinline void make_alias(void)
{
	unsigned	sum = 0;
	char		n = 0, dot = 0;

	for (char i = 0; i < 11; i++)
		alias[i] = ' ';
	for (char i = 0; i < want_len; i++)
	{
		char	c = upper(want[i]);
		sum = (sum << 5) + (sum >> 11);
		sum ^= c;
		if (c == '.')
			dot = i;
	}
	for (char i = 0; i < want_len && n < 2; i++)
	{
		char	c = upper(want[i]);
		if (plain(c))
		{
			alias[n] = c;
			n++;
		}
	}
	while (n < 2)
	{
		alias[n] = '_';
		n++;
	}
	for (char i = 0; i < 4; i++)
	{
		char	h = (char)(sum >> 12);
		alias[2 + i] = h < 10 ? '0' + h : 'A' - 10 + h;
		sum <<= 4;
	}
	alias[6] = '~';
	if (dot)
	{
		n = 8;
		for (char i = dot + 1; i < want_len && n < 11; i++)
		{
			char	c = upper(want[i]);
			if (plain(c))
			{
				alias[n] = c;
				n++;
			}
		}
	}
}

// Where a long name's 13 characters are in one of its entries
static const char	places[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};

static __noinline void long_piece(unsigned at)
{
	char	n = sec[at] & 0x1f;

	if (sec[at] & 0x40)
	{
		for (char i = 0; i <= NAME_MAX; i++)
			lname[i] = 0;
		lclus = at_clus;
		lsect = at_sect;
		lat = at;
		lstate = 1;
	}
	else if (n + 1 != lnext)
		lstate = 2;
	lnext = n;
	if (n == 0 || n > NAME_MAX / 13)
		lstate = 2;
	if (lstate != 1)
		return;
	char	to = (n - 1) * 13;
	for (char i = 0; i < 13; i++)
	{
		unsigned	c = get16(at + places[i]);
		if (c == 0 || c == 0xffff)
			break;
		lname[to + i] = c < 256 ? (char)c : 1;      // 1 is in no name we look for
	}
}

static __noinline bool same_long(void)
{
	for (char i = 0; i <= want_len; i++)
		if (upper(lname[i]) != upper(want[i]))
			return false;
	return true;
}

static __noinline bool same_short(unsigned at, const char * name, char n)
{
	for (char i = 0; i < n; i++)
		if (upper(sec[at + i]) != name[i])
			return false;
	return true;
}

// Look through the current folder for want, for an alias that is not taken, and for
// `need` free entries in a row. False: the card failed.
static __noinline bool find(void)
{
	bool	ended = false;

	found = alias_used = false;
	digits = lstate = slots = at_sect = 0;
	sectors = 0;
	at_clus = vol->folder;
	for (;;)
	{
		if (!get_sector(first_sector(at_clus) + at_sect))
			return false;
		sectors++;
		for (unsigned at = 0; at < 512; at += 32)
		{
			char	c = sec[at];
			if (c == 0)
				ended = true;
			if (ended || c == 0xe5)
			{
				lstate = 0;
				if (slots < need)
				{
					if (!slots)
					{
						slot_clus = at_clus;
						slot_sect = at_sect;
						slot_at = at;
					}
					slots++;
				}
				if (ended && slots >= need)
					return true;
				continue;
			}
			if (slots < need)
				slots = 0;
			char	attr = sec[at + 11];
			if ((attr & 0x0f) == 0x0f)
			{
				long_piece(at);
				continue;
			}
			if (!(attr & 0x08))
			{
				bool	s = is83 && same_short(at, want83, 11);
				if (lstate == 1 ? same_long() : (lstate == 0 && s))
				{
					found = true;
					found_sector = cached;
					found_at = at;
					found_attr = attr;
					found_clus = (get16(at + 26) | ((unsigned long)(get16(at + 20)) << 16)) & 0x0ffffffful;
					return true;
				}
				if (s)
					alias_used = true;
				if (need > 1 && same_short(at, alias, 7) && sec[at + 7] >= '1' && sec[at + 7] <= '8')
					digits |= (char)(1 << (sec[at + 7] - '1'));
			}
			lstate = 0;
		}
		at_sect++;
		if (at_sect == per_clus)
		{
			unsigned long	n = at_clus;
			if (!next_cluster(&n))
				return false;
			if (!n)
				return true;            // at_clus stays: the folder's last cluster
			at_clus = n;
			at_sect = 0;
		}
	}
}

// On to the next entry of a folder. False: the card failed
static __noinline bool step(unsigned long * clus, char * sect, unsigned * at)
{
	*at += 32;
	if (*at == 512)
	{
		*at = 0;
		(*sect)++;
		if (*sect == per_clus)
		{
			*sect = 0;
			return next_cluster(clus);
		}
	}
	return true;
}

// Make the folder one cluster longer, empty
static __noinline bool grow_folder(void)
{
	if (sectors >= 4096)                // 65536 entries is FAT32's limit
		return fail(K2_FILE_CARD_FULL);
	unsigned long	n = take_cluster();
	if (!n || !flush())
		return false;
	cached = NONE;
	far_fill((unsigned)sec, 0, 512);
	for (char i = 0; i < per_clus; i++)
		if (!put_sector(first_sector(n) + i))
			return false;
	if (!set_fat(at_clus, n))
		return false;
	if (!slots)
	{
		slot_clus = n;
		slot_sect = 0;
		slot_at = 0;
	}
	return flush();
}

static __noinline void put_file(unsigned at)
{
	put16(at + 20, (unsigned)(first >> 16));
	put16(at + 22, 0);
	put16(at + 24, DATE);
	put16(at + 26, (unsigned)first);
	put32(at + 28, size);
	dirty = true;
}

static __noinline bool new_entry(void)
{
	const char	*	name = want83;
	char			sum = 0;

	if (slots < need && !grow_folder())
		return false;
	if (!only83)
	{
		char	n = 0;
		while (n < 8 && (digits & (char)(1 << n)))
			n++;
		if (n == 8)
			return fail(K2_FILE_BAD_NAME);
		alias[7] = '1' + n;
		name = alias;
	}
	for (char i = 0; i < 11; i++)
		sum = (char)((sum << 7) | (sum >> 1)) + name[i];

	unsigned long	clus = slot_clus;
	char			sect = slot_sect;
	unsigned		at = slot_at;
	for (char k = need - 1; k > 0; k--)
	{
		if (!get_sector(first_sector(clus) + sect))
			return false;
		for (char i = 0; i < 32; i++)
			sec[at + i] = 0;
		sec[at] = k == need - 1 ? k | 0x40 : k;
		sec[at + 11] = 0x0f;
		sec[at + 13] = sum;
		char	from = (k - 1) * 13;
		for (char i = 0; i < 13; i++)
		{
			char	n = from + i;
			put16(at + places[i], n < want_len ? want[n] : n == want_len ? 0 : 0xffff);
		}
		dirty = true;
		if (!step(&clus, &sect, &at))
			return false;
	}
	if (!get_sector(first_sector(clus) + sect))
		return false;
	for (char i = 0; i < 32; i++)
		sec[at + i] = i < 11 ? name[i] : 0;
	sec[at + 11] = 0x20;
	put16(at + 16, DATE);
	put16(at + 18, DATE);
	put_file(at);
	return true;
}

bool change_dir(const char * path)
{
	if (!begin_volume())
		return false;
	unsigned long	was = vol->folder;
	char			part[NAME_MAX + 1];

	need = 0;
	if (*path == '/')
		vol->folder = vol->root;
	while (*path)
	{
		char	n = 0;
		while (*path && *path != '/' && n < NAME_MAX)
			part[n++] = *path++;
		part[n] = 0;
		bool	ok = *path == 0 || *path == '/';
		if (*path == '/')
			path++;
		if (ok && n == 0)
			continue;
		if (ok && part[0] == '.' && vol->folder == vol->root && (n == 1 || (n == 2 && part[1] == '.')))
			continue;                   // the main folder has neither
		if (!ok || !want_name(part))
			fail(K2_FILE_NOT_FOUND);
		else if (find() && !(found && (found_attr & 0x10)))
			fail(K2_FILE_NOT_FOUND);
		if (k2_load_error)
		{
			vol->folder = was;
			return false;
		}
		vol->folder = found_clus ? found_clus : vol->root;
	}
	return true;
}

unsigned load_dir(far_t dst, unsigned long max)
{
	if (!begin())
		return 0;
	if (max > 0xfffffful)
		max = 0xfffffful;
	fargs.addr = (unsigned)dst;
	fargs.bank = (char)(dst >> 16);
	fargs.near = (unsigned)max;
	bargs.b[5] = (char)(max >> 16);
	folder_list();
	return bargs.b[0] ? 0 : bargs.b[2] | ((unsigned)(bargs.b[3]) << 8);
}

bool create_file(const char * name)
{
	if (!begin_writing())
		return false;
	if (!want_name(name) || !good_name())
		return fail(K2_FILE_BAD_NAME);
	need = 1;
	if (!only83)
	{
		need = (want_len + 12) / 13 + 1;
		make_alias();
	}
	if (!find())
		return false;
	if (found && (found_attr & 0x11))   // a folder, or read-only
		return fail(K2_FILE_LOCKED);
	if (!found && alias_used)           // another file's short name
		return fail(K2_FILE_BAD_NAME);
	first = last = size = 0;
	left = 0;
	failed = false;
	k2_writing = true;
	return true;
}

static __noinline bool write_part(far_t src, unsigned long len)
{
	while (len)
	{
		unsigned	at = (unsigned)size & 511, n = 512 - at;
		if (!at)
		{
			if (!left)
			{
				unsigned long	c = take_cluster();
				if (!c)
					return false;
				if (!first)
					first = c;
				else if (!set_fat(last, c))
					return false;
				last = c;
				sector = first_sector(c);
				left = per_clus;
			}
			if (!flush())
				return false;
			cached = NONE;              // the buffer now holds the file's data
		}
		if (len < n)
			n = (unsigned)len;
		far_read((char *)sec + at, src, n);
		src += n;
		len -= n;
		size += n;
		if (at + n == 512)
		{
			if (!put_sector(sector))
				return false;
			sector++;
			left--;
		}
	}
	return true;
}

bool write_file_far(far_t src, unsigned long len)
{
	if (!k2_writing)
		return fail(K2_FILE_NOT_OPEN);
	if (!failed && !write_part(src, len))
		failed = true;
	return !failed;
}

__noinline bool write_file(const void * src, unsigned len)
{
	if (len)
		DRIVER_READS(src);
	return write_file_far((unsigned)src, len);
}

static __noinline bool finish(void)
{
	unsigned	at = (unsigned)size & 511;

	if (at)
	{
		far_fill((unsigned)sec + at, 0, 512 - at);
		if (!put_sector(sector))
			return false;
	}
	if (!flush())
		return false;
	if (found)
	{
		if (!get_sector(found_sector))
			return false;
		put_file(found_at);
		sec[found_at + 11] = found_attr | 0x20;     // changed since the last backup
	}
	else if (!new_entry())
		return false;
	return flush();
}

bool finish_file(void)
{
	if (!k2_writing)
		return fail(K2_FILE_NOT_OPEN);
	bool	ok = !failed && finish();
	k2_writing = false;
	if (ok)
		return (!found || free_chain(found_clus)) && end_writing();

	// Give the space back, unless the card itself is what failed.
	char	why = k2_load_error;
	if (why == K2_FILE_CARD_FULL || why == K2_FILE_BAD_NAME)
	{
		if (free_chain(first))
			end_writing();
	}
	return fail(why);
}

bool save_file(const char * name, far_t src, unsigned long len)
{
	if (!create_file(name))
		return false;
	write_file_far(src, len);
	return finish_file();
}

bool delete_file(const char * name)
{
	if (!begin_writing())
		return false;
	need = 0;
	if (!want_name(name) || !good_name())
		return fail(K2_FILE_BAD_NAME);
	if (!find())
		return false;
	if (!found)
		return fail(K2_FILE_NOT_FOUND);
	if (found_attr & 0x11)
		return fail(K2_FILE_LOCKED);
	if (lstate == 1)
	{
		unsigned long	clus = lclus;
		char			sect = lsect;
		unsigned		at = lat;
		for (;;)
		{
			if (!get_sector(first_sector(clus) + sect))
				return false;
			if (cached == found_sector && at == found_at)
				break;
			sec[at] = 0xe5;
			dirty = true;
			if (!step(&clus, &sect, &at))
				return false;
		}
	}
	else if (!get_sector(found_sector))
		return false;
	sec[found_at] = 0xe5;
	dirty = true;
	return flush() && free_chain(found_clus) && end_writing();
}
