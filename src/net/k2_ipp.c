#include "../k2_internal.h"
#include <string.h>

// ---- Printing: IPP over HTTP, with the pages as PWG raster (PWG 5102.4). The same file is
// in k2lib and k2flat. Lengths are in dots of 1/300 inch; `dots` is 2 at 600 per inch.
// __noinline: at -O3, oscar64 would copy these small functions everywhere.

#define FONT		0xf0a000ul      // VICKY's, so a program's own font prints as well
#define MARGIN		150             // top and bottom
#define COLUMNS		80
#define CHAR_W		3               // for each of a letter's 8 x 8 pixels
#define CHAR_H		5
#define LINE_H		50              // 60 lines on Letter paper

#define PRINT_JOB	0x0002
#define GET_PRINTER	0x000b

static char		host[64];
static unsigned	port;
static char		error;
static unsigned	status;

// ---- Sending, in HTTP chunks: three hex digits, CR LF, the bytes, CR LF.

// One buffer for both ways, because ipp_find() needs all of it.
#define OUT_SIZE	2048
#define IN_SIZE		1536
static char		buffer[OUT_SIZE + IN_SIZE];
#define out			buffer
#define in			(buffer + OUT_SIZE)
static unsigned	out_at;

__noinline static void fail(char why)
{
	if (!error)
		error = why;
}

static void flush(void)
{
	static const char	hex[] = "0123456789abcdef";
	unsigned	n = out_at - 5;
	if (n && !error)
	{
		out[0] = hex[n >> 8];
		out[1] = hex[(n >> 4) & 15];
		out[2] = hex[n & 15];
		out[3] = out[out_at] = '\r';
		out[4] = out[out_at + 1] = '\n';
		if (!tcp_send(out, out_at + 2))
			fail(K2_IPP_WIFI);
	}
	out_at = 5;
}

__noinline static void put(char c)
{
	out[out_at++] = c;
	if (out_at == OUT_SIZE - 2)
		flush();
}

__noinline static void put2(unsigned n)
{
	put(n >> 8);
	put(n & 255);
}

__noinline static void put4(unsigned n)
{
	put2(0);
	put2(n);
}

__noinline static void zeros(unsigned n)
{
	while (n--)
		put(0);
}

__noinline static void put_string(const char * s)
{
	while (*s)
		put(*s++);
}

__noinline static void attribute(char tag, const char * name, const char * value)
{
	put(tag);
	put2(strlen(name));
	put_string(name);
	put2(strlen(value));
	put_string(value);
}

// ---- Receiving.

static unsigned	in_at, in_end, chunk;
static bool		chunked, short_of;      // short_of: the answer is not all here yet

static char		media[48];
static unsigned	width, height;
static char		dots;
static bool		has_ready, has_color, has_grey;

__noinline static char next(void)
{
	if (chunked && !chunk)
	{
		while (in_at < in_end && in[in_at] <= ' ')
			in_at++;
		bool	digits = true;
		while (in_at < in_end && in[in_at] != '\n')
		{
			char	c = in[in_at++] | 32;
			if (c == ';')
				digits = false;
			if (digits && c >= '0' && c <= '9')
				chunk = (chunk << 4) | (c - '0');
			else if (digits && c >= 'a' && c <= 'f')
				chunk = (chunk << 4) | (c - 'a' + 10);
		}
		in_at++;
		if (!chunk)
			short_of = true;
	}
	if (in_at >= in_end)
		short_of = true;
	if (short_of)
		return 0;
	if (chunked)
		chunk--;
	return in[in_at++];
}

__noinline static unsigned next2(void)
{
	unsigned	n = next();
	return (n << 8) | next();
}

// Text or bytes of any length, cut to size and ended with a 0. Returns the real length.
static unsigned next_string(char * to, unsigned n, char size)
{
	unsigned	left = n;
	while (left && !short_of)
	{
		char	c = next();
		left--;
		if (size > 1)
		{
			*to++ = c;
			size--;
		}
	}
	*to = 0;
	return n;
}
// "8.5x" or "297mm", in thousandths. Leaves *s after the number.
static unsigned long number(const char ** s)
{
	unsigned long	n = 0;
	const char *	p = *s;
	char			places = 0;
	bool			point = false;
	for (; (*p >= '0' && *p <= '9') || *p == '.'; p++)
		if (*p == '.')
			point = true;
		else if (places < 3)
		{
			n = n * 10 + (*p - '0');
			if (point)
				places++;
		}
	for (; places < 3; places++)
		n *= 10;
	*s = p;
	return n;
}

// Paper sizes are in their names: na_letter_8.5x11in, iso_a4_210x297mm.
static void use_media(const char * name)
{
	const char *	p = name + strlen(name);
	while (p > name && p[-1] != '_')
		p--;
	unsigned long	w = number(&p);
	if (*p != 'x')
		return;
	p++;
	unsigned long	h = number(&p);
	if (*p == 'm')
	{
		w = (w * 3 + 127) / 254;
		h = (h * 3 + 127) / 254;
	}
	else
	{
		w = w * 3 / 10;
		h = h * 3 / 10;
	}
	if (w < 600 || w > 6000 || h < 900 || h > 9000)
		return;
	width = (unsigned)w;
	height = (unsigned)h;
	strcpy(media, name);
}

static void use(const char * name, const char * value, unsigned len)
{
	if (len < sizeof(media) && !has_ready)
	{
		if (!strcmp(name, "media-ready"))
		{
			has_ready = true;
			use_media(value);
		}
		else if (!strcmp(name, "media-default"))
			use_media(value);
	}
	if (!strcmp(name, "pwg-raster-document-type-supported"))
	{
		if (!strcmp(value, "srgb_8"))
			has_color = true;
		if (!strcmp(value, "sgray_8"))
			has_grey = true;
	}
	if (!strcmp(name, "pwg-raster-document-resolution-supported") && len == 9 && value[8] == 3)
	{
		unsigned	x = ((unsigned)value[2] << 8) | value[3];
		unsigned	y = ((unsigned)value[6] << 8) | value[7];
		if (x == 300 && y == 300)
			dots = 1;
		else if (x == 600 && y == 600 && !dots)
			dots = 2;
	}
}

static bool header_is(const char * name)    // the header line at in_at
{
	for (unsigned i = in_at; *name; i++, name++)
		if (i >= in_end || (in[i] | 32) != *name)
			return false;
	return true;
}

// Read the answer from its start. false: it is not complete. Fills in what use() finds.
__noinline static bool parse(void)
{
	unsigned	http;
	in_at = 0;
	do
	{
		if (in_end - in_at < 12)
			return false;
		http = (in[in_at + 9] - '0') * 100u + (in[in_at + 10] - '0') * 10 + (in[in_at + 11] - '0');
		chunked = false;
		while (in_at < in_end && in[in_at] != '\r')
		{
			if (header_is("transfer-encoding:"))
				chunked = true;
			while (in_at < in_end && in[in_at] != '\n')
				in_at++;
			in_at++;
		}
		in_at += 2;
		if (in_at > in_end)
			return false;
	}
	while (http == 100);                    // "continue": the real one follows
	if (http != 200)
	{
		status = http;
		fail(K2_IPP_NOT_IPP);
		return true;
	}

	static char	name[48], value[64];
	chunk = 0;
	short_of = false;
	next2();                                // version
	unsigned	s = next2();
	next2();                                // request number
	next2();
	name[0] = 0;
	for (;;)
	{
		char	tag = next();
		if (short_of)
			return false;
		if (tag == 3)
			break;
		if (tag < 0x10)                     // another group
			continue;
		unsigned	n = next2();
		if (n)                              // none: one more value of the last one
			next_string(name, n, sizeof(name));
		n = next_string(value, next2(), sizeof(value));
		if (short_of)
			return false;
		use(name, value, n);
	}
	status = s;
	if (s >= 0x100)
		error = K2_IPP_REFUSED;             // also the reason, if sending failed
	return true;
}

// ---- Requests.

__noinline static void request(char operation)
{
	static char	text[176];

	tcp_buffer(in, IN_SIZE);
	bool	open = false;                   // a sleeping printer can miss the first try
	for (char i = 0; i < 3 && !open; i++)
		open = tcp_open(host, port);
	if (!open)
	{
		fail(K2_IPP_WIFI);
		return;
	}
	sprintf(text, "POST /ipp/print HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: application/ipp\r\n"
		"Transfer-Encoding: chunked\r\n\r\n", host, port);
	if (!tcp_send(text, strlen(text)))
	{
		fail(K2_IPP_WIFI);
		tcp_close();
		return;
	}
	out_at = 5;
	put2(0x0101);                           // IPP 1.1
	put2(operation);
	put4(1);
	put(1);
	attribute(0x47, "attributes-charset", "utf-8");
	attribute(0x48, "attributes-natural-language", "en");
	sprintf(text, "ipp://%s:%u/ipp/print", host, port);
	attribute(0x45, "printer-uri", text);
	attribute(0x42, "requesting-user-name", "K2");
}

// Send the end, wait for the answer, and hang up.
__noinline static void finish(char seconds)
{
	bool	sent = error != K2_IPP_WIFI, whole;

	flush();
	if (!error && !tcp_send("0\r\n\r\n", 5))
		fail(K2_IPP_WIFI);
	in_end = tcp_wait(0);                   // it may be here already
	while (!(whole = parse()))
	{
		unsigned	n = tcp_wait(sent ? seconds : 1);
		if (n == in_end)
			break;
		in_end = n;
	}
	if (!whole)
		fail(K2_IPP_NO_ANSWER);
	tcp_close();
	tcp_buffer(0, 0);
}

// ---- The page, from top to bottom: rows of runs of one colour.

static const char	white[3] = {255, 255, 255};
static char			pen[3], run_color[3];
static unsigned		run_dots, rows_left, margin;
static char			colors, size, columns;
static bool			in_job, in_page;

static char		line[256];
static char		line_len;

__noinline static void end_run(void)
{
	while (run_dots)
	{
		char	n = run_dots > 128 ? 128 : (char)run_dots;
		put(n - 1);
		put(run_color[0]);
		if (colors == 3)
		{
			put(run_color[1]);
			put(run_color[2]);
		}
		run_dots -= n;
	}
}

__noinline static void run(const char * color, unsigned n)
{
	if (color[0] != run_color[0] || (colors == 3 && (color[1] != run_color[1] || color[2] != run_color[2])))
	{
		end_run();
		run_color[0] = color[0];
		run_color[1] = color[1];
		run_color[2] = color[2];
	}
	run_dots += dots == 2 ? n + n : n;
}

__noinline static void begin_row(char high)            // up to 128
{
	put(dots == 2 ? high + high - 1 : high - 1);
	rows_left -= high;
}

__noinline static void blank(unsigned high)
{
	while (high && !error)
	{
		char	n = high > 128 ? 128 : (char)high;
		begin_row(n);
		run(white, width);
		end_run();
		high -= n;
	}
}

static void to_grey(char * c)
{
	if (colors == 1)
		c[0] = (77u * c[0] + 150u * c[1] + 29u * c[2]) >> 8;
}

static void start_page(void)
{
	if (!in_job && !error)
	{
		in_job = true;
		request(PRINT_JOB);
		attribute(0x42, "job-name", "K2");
		attribute(0x49, "document-format", "image/pwg-raster");
		put(2);
		attribute(0x44, "media", media);
		attribute(0x44, "print-scaling", "none");
		put(3);
		put_string("RaS2");
	}
	unsigned	dpi = 300 * dots, w = width * dots, h = height * dots;

	put_string("PwgRaster");
	zeros(276 - 9);
	put4(dpi);
	put4(dpi);
	zeros(340 - 284);
	put4(1);                                // copies
	zeros(352 - 344);
	put4((unsigned)(width * 6ul / 25));     // points
	put4((unsigned)(height * 6ul / 25));
	zeros(372 - 360);
	put4(w);
	put4(h);
	zeros(4);
	put4(8);                                // bits per colour, per pixel, bytes per row
	put4(8 * colors);
	put4(w * colors);
	zeros(4);
	put4(colors == 3 ? 19 : 18);            // sRGB, or grey
	zeros(16);
	put4(colors);
	zeros(456 - 424);
	put4(1);                                // not mirrored
	put4(1);
	zeros(1732 - 464);
	put_string(media);
	zeros(64 - strlen(media));

	in_page = true;
	rows_left = height;
	run_dots = 0;
	blank(MARGIN);
}

// Room for something this high, on the next page if need be.
__noinline static void need(unsigned high)
{
	if (in_page && rows_left < high + MARGIN)
	{
		blank(rows_left);
		in_page = false;
	}
	if (!in_page)
		start_page();
}

__noinline static void end_line(void)
{
	need(LINE_H * size);
	for (char row = 0; row < 8 && line_len && !error; row++)
	{
		begin_row(CHAR_H * size);
		run(white, margin);
		unsigned	n = 0;
		bool		ink = false;
		char		pixel = CHAR_W * size;
		for (char i = 0; i < line_len; i++)
		{
			char	bits = far_peek(FONT + 8u * line[i] + row);
			for (char b = 0; b < 8; b++)
			{
				if (((bits & 0x80) != 0) != ink)
				{
					if (n)
						run(ink ? pen : white, n);
					ink = !ink;
					n = 0;
				}
				n += pixel;
				bits <<= 1;
			}
		}
		if (n)
			run(ink ? pen : white, n);
		run(white, width - margin - 8u * pixel * line_len);
		end_run();
	}
	blank(line_len ? (LINE_H - 8 * CHAR_H) * size : LINE_H * size);
	line_len = 0;
}

// ---- The calls.

bool ipp_open(const char * printer, bool color)
{
	error = K2_IPP_OK;
	status = 0;
	in_job = in_page = false;
	line_len = 0;
	port = 631;
	char	n = 0;
	while (printer[n] && printer[n] != ':' && n < sizeof(host) - 1)
	{
		host[n] = printer[n];
		n++;
	}
	host[n] = 0;
	if (printer[n] == ':')
		port = atoi(printer + n + 1);

	width = 2550;
	height = 3300;
	strcpy(media, "na_letter_8.5x11in");
	dots = 0;
	has_ready = has_color = has_grey = false;
	request(GET_PRINTER);
	if (!error)
	{
		attribute(0x44, "requested-attributes", "media-ready");
		attribute(0x44, "", "media-default");
		attribute(0x44, "", "pwg-raster-document-resolution-supported");
		attribute(0x44, "", "pwg-raster-document-type-supported");
		put(3);
		finish(15);
	}
	if (!error && (!dots || (!has_color && !has_grey)))
		fail(K2_IPP_FORMAT);

	colors = has_color && (color || !has_grey) ? 3 : 1;
	margin = width >= 24 * COLUMNS + 150 ? (width - 24 * COLUMNS) / 2 : 75;
	ipp_size(1);
	ipp_color(0, 0, 0);
	return !error;
}

void ipp_size(char s)
{
	if (line_len)
		end_line();
	size = s < 1 ? 1 : s > 8 ? 8 : s;
	columns = (width - 2 * margin) / (8 * CHAR_W) / size;
}

void ipp_color(char r, char g, char b)
{
	if (line_len)
		end_line();
	pen[0] = r;
	pen[1] = g;
	pen[2] = b;
	to_grey(pen);
}

bool ipp_text(const char * text)
{
	for (; *text && !error; text++)
	{
		char	c = *text;
		if (c == '\n')
			end_line();
		else if (c == '\f')
			ipp_page();
		else if (c != '\r')
		{
			if (line_len == columns)
				end_line();
			line[line_len++] = c;
		}
	}
	return !error;
}

bool ipp_bitmap(char s)
{
	static char	pixels[K2_WIDTH];

	if (error)
		return false;
	if (line_len)
		end_line();
	s = s < 1 ? 1 : s > 6 ? 6 : s;
	while (s > 1 && (margin + (unsigned)K2_WIDTH * s > width || (unsigned)K2_HEIGHT * s > height - 2 * MARGIN))
		s--;
	need((unsigned)K2_HEIGHT * s);
	for (unsigned y = 0; y < K2_HEIGHT && !error; y++)
	{
		far_read(pixels, K2_BITMAP + (unsigned long)y * K2_WIDTH, K2_WIDTH);
		begin_row(s);
		run(white, margin);
		for (unsigned x = 0; x < K2_WIDTH;)
		{
			char		p = pixels[x], c[3];
			unsigned	n = 0, at = 0xd000 + 4u * p;
			do
			{
				n += s;
				x++;
			}
			while (x < K2_WIDTH && pixels[x] == p);
			c[0] = io_read(1, at + 2);      // B, G, R, 0
			c[1] = io_read(1, at + 1);
			c[2] = io_read(1, at);
			to_grey(c);
			run(c, n);
		}
		run(white, width - margin - (unsigned)K2_WIDTH * s);
		end_run();
	}
	return !error;
}

bool ipp_page(void)
{
	if (line_len && !error)
		end_line();
	if (in_page)
		blank(rows_left);
	in_page = false;
	return !error;
}

bool ipp_close(void)
{
	ipp_page();
	if (in_job)
		finish(60);
	in_job = false;
	return !error;
}

// ---- Finding printers: one question by multicast DNS, "who has _ipp._tcp?". It comes from
// an ordinary port, so each printer answers to us alone, in one message with all there is
// to know: PTR gives a printer's name, SRV its host and port, TXT what it can do, A the address.

#define DNS_A		1
#define DNS_PTR		12
#define DNS_TXT		16
#define DNS_SRV		33
#define ROUNDS		3               // answers can get lost, and some printers sleep
#define ROUND		75              // frames

static const char	question[33] = {
	'K', '2', 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
	4, '_', 'i', 'p', 'p', 4, '_', 't', 'c', 'p', 5, 'l', 'o', 'c', 'a', 'l', 0, 0, DNS_PTR, 0, 1
};

static char *	msg;                    // the answer looked at, and how much there is of it
static unsigned	msg_len;
static unsigned	rec_type, rec_data, rec_len;    // of the record looked at
static unsigned	records, first_record;

__noinline static unsigned msg2(unsigned at)
{
	return ((unsigned)msg[at] << 8) | msg[at + 1];
}

// Names are labels with their length in front. $C0 and up points to the rest, elsewhere.
// Where is the label that `at` means? 0: nowhere.
__noinline static unsigned label(unsigned at)
{
	for (char hops = 0; hops < 8 && at < msg_len; hops++)
	{
		if (msg[at] < 64)
			return at + msg[at] < msg_len ? at : 0;
		if (at + 1 >= msg_len)
			break;
		at = msg2(at) & 0x3fff;
	}
	return 0;
}

__noinline static char lower(char c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

__noinline static bool same_name(unsigned a, unsigned b)
{
	for (char labels = 0; labels < 32; labels++)
	{
		a = label(a);
		b = label(b);
		if (!a || !b || msg[a] != msg[b])
			return false;
		char	n = msg[a];
		if (!n || a == b)
			return true;
		for (; n; n--)
			if (lower(msg[++a]) != lower(msg[++b]))
				return false;
		a++;
		b++;
	}
	return false;
}

__noinline static unsigned after_name(unsigned at)
{
	while (at < msg_len)
	{
		char	n = msg[at];
		if (n >= 64)
			return at + 2;
		at += n + 1u;
		if (!n)
			break;
	}
	return at;
}

// Fills in rec_*. Returns where the next record starts, 0 if this one is not all there.
__noinline static unsigned read_record(unsigned at)
{
	at = after_name(at);
	if (at + 10 > msg_len)
		return 0;
	rec_type = msg2(at);
	rec_len = msg2(at + 8);
	rec_data = at + 10;
	return rec_len > msg_len - rec_data ? 0 : rec_data + rec_len;
}

// The record of this type and this owner, in rec_*.
__noinline static bool find_record(unsigned type, unsigned owner)
{
	unsigned	at = first_record;
	for (unsigned i = 0; i < records; i++)
	{
		unsigned	end = read_record(at);
		if (rec_type == type && same_name(at, owner))
			return true;
		at = end;
	}
	return false;
}

// Is `text` in these n bytes, or only at their start? In lower case.
__noinline static bool has_text(const char * p, char n, const char * text, bool anywhere)
{
	for (; n; n--, p++)
	{
		char	i = 0;
		while (text[i] && i < n && lower(p[i]) == text[i])
			i++;
		if (!text[i])
			return true;
		if (!anywhere)
			break;
	}
	return false;
}

// Adds the printer with this name, if it is new and we can print on it.
static bool add_printer(unsigned name, K2Printer * to, char count)
{
	if (!find_record(DNS_SRV, name) || rec_len < 7)
		return false;
	unsigned	at_port = msg2(rec_data + 4), at_host = rec_data + 6;
	if (!find_record(DNS_TXT, name))
		return false;
	bool	raster = false, color = false;
	for (unsigned at = rec_data, end = rec_data + rec_len; at < end;)
	{
		char			n = msg[at++];
		const char *	p = msg + at;
		if (n > end - at)
			break;
		if (has_text(p, n, "pdl=", false))
			raster = has_text(p, n, "image/pwg-raster", true);
		else if (has_text(p, n, "color=t", false))
			color = true;
		else if (has_text(p, n, "rp=", false) && !(n == 12 && has_text(p, n, "rp=ipp/print", false)))
			return false;               // ipp_open() knows no other path
		at += n;
	}
	if (!raster || !find_record(DNS_A, at_host) || rec_len != 4)
		return false;

	K2Printer *		p = to + count;
	const char *	a = msg + rec_data;
	sprintf(p->address, at_port == 631 ? "%u.%u.%u.%u" : "%u.%u.%u.%u:%u",
		(unsigned)a[0], (unsigned)a[1], (unsigned)a[2], (unsigned)a[3], at_port);
	for (char i = 0; i < count; i++)
		if (!strcmp(to[i].address, p->address))
			return false;
	p->color = color;
	name = label(name);
	char	size = 0;
	for (char n = msg[name]; n; n--)
	{
		char	c = msg[++name];
		if (c >= 0xc0)                  // the first byte of a letter in UTF-8
			c = '?';
		if (c >= ' ' && c < 127 && size < sizeof(p->name) - 1)
			p->name[size++] = c;
	}
	p->name[size] = 0;
	return true;
}

// All printers in the answer at msg. Returns its length, or 0 if it is not all there.
static unsigned read_answer(K2Printer * list, char max, char * count)
{
	unsigned	at = 12;
	for (unsigned i = msg2(4); i; i--)  // our question, again
	{
		at = after_name(at) + 4;
		if (at > msg_len)
			return 0;
	}
	first_record = at;
	records = msg2(6) + msg2(8) + msg2(10);
	unsigned	end = 0;
	for (unsigned i = 0; i < records; i++)
	{
		at = read_record(at);
		if (!at)
			records = i;                // cut off: what came before may do
		else if (i + 1 == records)
			end = at;
	}
	at = first_record;
	for (unsigned i = 0; i < records && *count < max; i++)
	{
		unsigned	next_at = read_record(at), name = label(rec_data);
		if (rec_type == DNS_PTR && name && same_name(at, 12) && add_printer(name, list, *count))
			++*count;
		at = next_at;
	}
	return end;
}

char ipp_find(K2Printer * list, char max)
{
	char	count = 0;
	bool	open = false;

	if (in_job)                         // the buffer is in use
		return 0;
	error = K2_IPP_OK;
	status = 0;
	for (char i = 0; i < 3 && !open; i++)
		open = k2_net_open("UDP", "224.0.0.251", 5353);
	if (!open)
		fail(K2_IPP_WIFI);
	for (char i = 0; i < ROUNDS && !error && count < max; i++)
	{
		tcp_buffer(buffer, sizeof(buffer));
		unsigned	start = frame_count(), n = 0;
		if (!tcp_send(question, sizeof(question)))
			fail(K2_IPP_WIFI);
		while (!error && frame_count() - start < ROUND)
			n = tcp_wait(1);
		if (n)
		{
			char	ip[16];
			wifi_address(ip, 0);        // the last byte only comes out when another one follows
			n = tcp_wait(0);
		}
		for (unsigned at = 0; at + 12 < n;)
		{
			unsigned	len = 0;
			msg = buffer + at;
			if (msg[0] == 'K' && msg[1] == '2' && (msg[2] & 0x80))
			{
				msg_len = n - at;
				len = read_answer(list, max, &count);
			}
			at += len ? len : 1;
		}
	}
	if (open)
		tcp_close();
	tcp_buffer(0, 0);
	return count;
}

char ipp_error(void)
{
	return error;
}

unsigned ipp_status(void)
{
	return status;
}
