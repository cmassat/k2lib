// Looks through the SD card's folders, and writes a note in the one it shows.
// It only ever writes or deletes a file called K2 NOTE.TXT.
#include <k2.h>

static far_t entries;
#define MOST	1024            // of them
#define ROWS	40
#define NOTE	"K2 NOTE.TXT"

static struct K2DirEntry	entry;
static unsigned				order[MOST];    // folders first
static unsigned				count, cursor, top;
static char					path[256];

static void get(unsigned i)
{
	far_read(&entry, entries + order[i] * (unsigned long)sizeof(entry), sizeof(entry));
}

static void status(const char * text)
{
	text_goto(2, 56);
	printf("%-70s", text);
}

static void error(void)
{
	text_goto(2, 56);
	printf("ERROR %-64d", file_error());
}

static void row(unsigned i)
{
	text_goto(2, 8 + (char)(i - top));
	if (i >= count)
	{
		printf("%-70s", "");
		return;
	}
	get(i);
	printf("%c %-53s", i == cursor ? '>' : ' ', entry.name);
	if (entry.attr & K2_DIR_FOLDER)
		printf("%12s", "FOLDER");
	else
		printf("%12lu", entry.size);
}

static void draw(void)
{
	if (cursor < top)
		top = cursor;
	if (cursor >= top + ROWS)
		top = cursor - ROWS + 1;
	for (char i = 0; i < ROWS; i++)
		row(top + i);
}

static void list(void)
{
	unsigned	n = load_dir(entries, MOST * 64ul);

	if (!n && file_error())
		error();
	count = 0;
	for (char pass = 0; pass < 2; pass++)
		for (unsigned i = 0; i < n; i++)
		{
			far_read(&entry, entries + i * (unsigned long)sizeof(entry), sizeof(entry));
			bool	folder = (entry.attr & K2_DIR_FOLDER) != 0;
			if (folder == (pass == 0) && !(entry.name[0] == '.' && entry.length == 1))
			{
				order[count] = i;
				count++;
			}
		}
	cursor = top = 0;
	text_goto(2, 6);
	printf("FOLDER  /%-60s", path);
	draw();
}

static void enter(const char * name)
{
	if (!change_dir(name))
	{
		error();
		return;
	}
	unsigned	n = 0;
	while (path[n])
		n++;
	if (name[0] == '.')             // up: drop the last name
	{
		while (n && path[n] != '/')
			n--;
		path[n] = 0;
	}
	else
	{
		if (n && n < sizeof(path) - 1)
			path[n++] = '/';
		while (*name && n < sizeof(path) - 1)
			path[n++] = *name++;
		path[n] = 0;
	}
	status("");
	list();
}

static void write_note(void)
{
	static const char	text[] = "Written by k2lib";
	static char			back[40];

	if (!create_file(NOTE))
	{
		error();
		return;
	}
	write_file(text, sizeof(text) - 1);
	if (!finish_file() || !open_file(NOTE))
	{
		error();
		return;
	}
	unsigned	n = read_file(back, sizeof(back) - 1);
	back[n] = 0;
	close_file();
	list();
	text_goto(2, 56);
	printf("SAVED: %-60s", back);
}

int main(void)
{
	entries = sram_alloc(MOST * 64ul);
	if (!entries)
		return 1;
	init_text();
	init_input();
	text_goto(2, 2);
	puts("FILES ON THE SD CARD");
	puts("  UP, DOWN  CHOOSE   RETURN  OPEN FOLDER   BACKSPACE  FOLDER ABOVE");
	puts("  W  WRITE " NOTE "   D  DELETE IT   STOP (ESC)  LEAVE");
	if (init_sd())
		list();
	else
		error();

	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		input_update();
		switch (key_get())
		{
		case K2_CH_UP:
			if (cursor)
			{
				cursor--;
				draw();
			}
			break;
		case K2_CH_DOWN:
			if (cursor + 1 < count)
			{
				cursor++;
				draw();
			}
			break;
		case K2_CH_RETURN:
			if (count)
			{
				get(cursor);
				if (entry.attr & K2_DIR_FOLDER)
					enter(entry.name);
			}
			break;
		case K2_CH_BACKSPACE:
			if (path[0])
				enter("..");
			break;
		case 'w':
		case 'W':
			write_note();
			break;
		case 'd':
		case 'D':
			if (delete_file(NOTE))
			{
				list();
				status("DELETED " NOTE);
			}
			else
				error();
			break;
		}
	}
	k2_reset();
	return 0;
}
