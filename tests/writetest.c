// Folders and writing files, on a card image only: tests/checkcard.py knows what must
// be on it afterwards. Not for a card you care about.
#include <k2.h>

#define DATA	0x060000ul              // what is written; byte i is i * 7 + i / 256 * 13
#define BACK	0x0a0000ul              // what is read back
#define LIST	0x0e0000ul

static char	buf[256], other[256];

static void check(const char * what, bool ok)
{
	printf("%s %s %d\n", ok ? "ok  " : "BAD ", what, file_error());
}

static void error(const char * what, bool result, char want)
{
	bool	ok = !result && file_error() == want;
	printf("%s %s: %d\n", ok ? "ok  " : "BAD ", what, file_error());
}

static bool same(const char * name, unsigned long size)
{
	if (!load_file(name, BACK, 0x40000ul) || file_size() != size)
		return false;
	for (unsigned long at = 0; at < size; at += 256)
	{
		unsigned	n = size - at < 256 ? (unsigned)(size - at) : 256;
		far_read(buf, DATA + at, n);
		far_read(other, BACK + at, n);
		for (unsigned i = 0; i < n; i++)
			if (buf[i] != other[i])
				return false;
	}
	return true;
}

static void save(const char * name, unsigned long size)
{
	bool	ok = save_file(name, DATA, size) && same(name, size);
	printf("%s %s, %lu bytes: %d\n", ok ? "ok  " : "BAD ", name, size, file_error());
}

int main(void)
{
	init_text();
	error("before init", save_file("EARLY.DAT", DATA, 10), K2_FILE_NOT_OPEN);
	if (!init_sd())
	{
		printf("BAD card: %02x\n", file_error());
		return 0;
	}
	for (unsigned k = 0; k < 1024; k++)
	{
		char	c = (char)k * 13;
		for (unsigned i = 0; i < 256; i++)
		{
			buf[i] = c;
			c += 7;
		}
		far_write(DATA + ((unsigned long)k << 8), buf, 256);
	}

#ifdef CUT
	save("SAVE.DAT", 9000);
	save("SAVE.DAT", 12000);
	save("A new, long name.txt", 700);
	check("delete", delete_file("SAVE.DAT"));
#elif defined(FULL)
	error("too much", save_file("BIG.DAT", DATA, 60000ul), K2_FILE_CARD_FULL);
	error("not there", open_file("BIG.DAT"), K2_FILE_NOT_FOUND);
	save("SMALL.DAT", 5000);
	error("replace with too much", save_file("SMALL.DAT", DATA, 60000ul), K2_FILE_CARD_FULL);
	check("old one is whole", same("SMALL.DAT", 5000));
#elif defined(FAILS)
	error("bad sector", save_file("SAVE.DAT", DATA, 60000ul), K2_FILE_WRITE_ERROR);
	error("not there", open_file("SAVE.DAT"), K2_FILE_NOT_FOUND);
#else
	save("SAVE.DAT", 5000);
	save("SAVE.DAT", 70001ul);          // longer, shorter, empty, and back
	save("save.dat", 100);
	save("SAVE.DAT", 0);
	save("SAVE.DAT", 512);
	save("Big one.bin", 200000ul);
	save("My high scores.txt", 1234);
	save("My high scores.txt", 1024);
	save("lower.txt", 513);
	save("NODOT", 3);
	save("exactly fifty-two characters, the longest it can.txt", 40);

	bool	ok = create_file("pieces.bin");
	unsigned long	n = 0;
	for (unsigned i = 0; i < 60; i++)
	{
		unsigned	len = 1 + i * 4;
		far_read(buf, DATA + n, len);
		ok = write_file(buf, len) && ok;
		n += len;
	}
	error("open while writing", open_file("SAVE.DAT"), K2_FILE_BUSY);
	error("create while writing", create_file("SAVE.DAT"), K2_FILE_BUSY);
	error("folder while writing", change_dir("Media"), K2_FILE_BUSY);
	ok = finish_file() && ok;
	check("pieces", ok && same("pieces.bin", n));
	error("finish twice", finish_file(), K2_FILE_NOT_OPEN);
	error("write to nothing", write_file(buf, 5), K2_FILE_NOT_OPEN);

	error("bad name", save_file("what?.txt", DATA, 5), K2_FILE_BAD_NAME);
	error("no name", save_file("", DATA, 5), K2_FILE_BAD_NAME);
	error("path", save_file("Media/x", DATA, 5), K2_FILE_BAD_NAME);
	error("dot", save_file("name.", DATA, 5), K2_FILE_BAD_NAME);
	error("53 characters", save_file("exactly fifty-three characters, one more than it c.txt", DATA, 5), K2_FILE_BAD_NAME);
	error("a folder", save_file("media", DATA, 5), K2_FILE_LOCKED);
	error("read-only", save_file("LOCKED.TXT", DATA, 5), K2_FILE_LOCKED);
	error("delete read-only", delete_file("LOCKED.TXT"), K2_FILE_LOCKED);
	error("delete a folder", delete_file("Media"), K2_FILE_LOCKED);
	error("delete nothing", delete_file("nothing.txt"), K2_FILE_NOT_FOUND);

	error("no such folder", change_dir("Nowhere"), K2_FILE_NOT_FOUND);
	error("a file, not a folder", change_dir("SAVE.DAT"), K2_FILE_NOT_FOUND);
	check("up from the top", change_dir("..") && same("SAVE.DAT", 512));
	check("into Media", change_dir("Media"));
	error("left behind", open_file("SAVE.DAT"), K2_FILE_NOT_FOUND);
	save("SAVE.DAT", 300);
	static char	name[] = "note number 00.txt";
	for (char i = 0; i < 40; i++)       // makes the folder several clusters long
	{
		name[12] = '0' + i / 10;
		name[13] = '0' + i % 10;
		if (!save_file(name, DATA, 10 + i))
			error("note", false, 0);
	}
	check("delete 1", delete_file("note number 07.txt"));
	check("delete 2", delete_file("note number 08.txt"));
	error("deleted", open_file("note number 07.txt"), K2_FILE_NOT_FOUND);
	save("in the gap.txt", 77);
	check("deeper", change_dir("deep folder"));
	save("Deep.txt", 600);
	error("half a path", change_dir("../../Media/none"), K2_FILE_NOT_FOUND);
	check("still deep", same("Deep.txt", 600));
	check("up", change_dir("..") && same("in the gap.txt", 77));

	unsigned	count = load_dir(LIST, 0x10000ul), files = 0;
	struct K2DirEntry	e;
	for (unsigned i = 0; i < count; i++)
	{
		far_read(&e, LIST + i * (unsigned long)sizeof(e), sizeof(e));
		if (!(e.attr & K2_DIR_FOLDER))
			files++;
		else if (e.name[0] != '.')
			printf("folder %s\n", e.name);
	}
	printf("%s list %u %u\n", files == 40 && count == 43 ? "ok  " : "BAD ", count, files);
	error("no room for the list", load_dir(LIST, 128) != 0, K2_FILE_TOO_BIG);
	check("path", change_dir("/media/DEEP FOLDER/") && same("deep.txt", 600));
	check("top", change_dir("/") && same("SAVE.DAT", 512));
#endif
	puts("WRITETEST DONE");
	return 0;
}
