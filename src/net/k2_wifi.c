#include "../k2_internal.h"
#include <string.h>

// ---- WizFi360 Wi-Fi module: AT commands over a UART at 115200 baud.

#define UART_CTRL	0xf01d80ul
#define UART_DATA	0xf01d81ul
#define RX_EMPTY	2
#define TX_EMPTY	4

#define SECOND		60              // frames
#define SEND_MAX	2048            // for one AT+CIPSEND

enum WifiReply
{
	R_NONE, R_OK, R_ERROR, R_BUSY, R_PROMPT, R_SENT
};

static char	line[80], last_line[80];
static char	address[40];            // 16 will do, but -O3 would put that in the zero page
static char	network[33];
static char	command[224];           // a join with every character escaped fits
static char	error;
static char	filled;                 // characters in line so far

static char *	in;                 // where to put what comes in over TCP
static unsigned	in_size, in_count;
static bool		in_closed;
static char		packet_at;          // characters of "+IPD," seen; IN_PACKET: inside its data
static unsigned	packet_left;
#define IN_PACKET	6

static void pause(unsigned frames)
{
	unsigned	start = frame_count();
	while (frame_count() - start < frames)
		;
}

static bool uart_put(char c)
{
	if (!(far_peek(UART_CTRL) & TX_EMPTY))
	{
		unsigned	start = frame_count();
		while (!(far_peek(UART_CTRL) & TX_EMPTY))
			if (frame_count() - start > SECOND)
				return false;
	}
	far_poke(UART_DATA, c);
	return true;
}

static bool uart_print(const char * s)
{
	while (*s)
		if (!uart_put(*s++))
			return false;
	return true;
}

// Every byte from the module goes through here. It takes out the data from the other side,
// which comes at any time as "+IPD,", its length, ":" and the bytes. true: c was part of it.
static bool received(char c)
{
	static const char	tag[] = "+IPD,";
	if (packet_at < 5)
	{
		packet_at = c == tag[packet_at] ? packet_at + 1 : c == '+';
		packet_left = 0;
		return false;
	}
	if (packet_at == 5)
	{
		if (c >= '0' && c <= '9')
		{
			packet_left = packet_left * 10 + (c - '0');
			return false;
		}
		packet_at = c == ':' && packet_left ? IN_PACKET : 0;
		return packet_at == IN_PACKET;
	}
	for (;;)
	{
		if (in_count < in_size)
			in[in_count++] = c;
		if (!--packet_left)
		{
			packet_at = 0;
			return true;
		}
		if (far_peek(UART_CTRL) & RX_EMPTY)         // the rest comes later
			return true;
		c = far_peek(UART_DATA);
	}
}

// Throw away late replies, until nothing has come for some frames.
static void drain(char quiet)
{
	unsigned	begin = frame_count(), start = begin;
	while (frame_count() - start < quiet && frame_count() - begin < 5 * SECOND)
		if (!(far_peek(UART_CTRL) & RX_EMPTY))
		{
			received(far_peek(UART_DATA));
			start = frame_count();
		}
	filled = 0;
}

// Text in quotes, with \ before special characters.
static void unquote(char * to, const char * from, char size)
{
	char	n = 0;
	if (*from == '"')
		from++;
	while (*from && *from != '"' && n < size - 1)
	{
		if (*from == '\\' && from[1])
			from++;
		to[n++] = *from++;
	}
	to[n] = 0;
}

static char read_reply(unsigned frames)
{
	unsigned	start = frame_count();

	while (frame_count() - start < frames)
	{
		if (far_peek(UART_CTRL) & RX_EMPTY)
			continue;
		char	c = far_peek(UART_DATA);
		if (received(c))
		{
			filled = 0;
			continue;
		}
		if (filled == 0 && c == '>')
			return R_PROMPT;

		// The CR ends a line: the UART can hold the LF back until another byte comes.
		if (c != '\r' && c != '\n')
		{
			if (filled < sizeof(line) - 1 && (filled || c != ' '))
				line[filled++] = c;
			continue;
		}
		if (filled == 0)
			continue;
		line[filled] = 0;
		filled = 0;
		if (line[0] == 'A' && line[1] == 'T')       // an echo, perhaps with a password
			continue;
		strcpy(last_line, line);

		if (!strcmp(line, "OK"))
			return R_OK;
		if (!strcmp(line, "SEND OK"))
			return R_SENT;
		if (!strcmp(line, "ERROR") || !strcmp(line, "FAIL") || !strcmp(line, "SEND FAIL"))
			return R_ERROR;
		if (!strncmp(line, "busy ", 5))
			return R_BUSY;
		if (!strcmp(line, "CLOSED"))
			in_closed = true;
		if (!strncmp(line, "+CIFSR:STAIP,", 13))
			unquote(address, line + 13, sizeof(address));
		if (!strncmp(line, "+CWJAP_", 7))           // CUR or DEF, then : or =
		{
			if (line[11] >= '1' && line[11] <= '4')
				error = line[11] - '0';
			else if (line[11] == '"')
				unquote(network, line + 11, sizeof(network));
		}
	}
	strcpy(last_line, "(no reply)");
	return R_NONE;
}

// Send a command and wait for the reply that should end it.
static bool at(const char * cmd, char wanted, unsigned frames)
{
	error = K2_WIFI_OK;
	for (char attempt = 0; attempt < 8; attempt++)
	{
		drain(wanted == R_PROMPT ? 2 : 6);
		if (!uart_print(cmd) || !uart_print("\r\n"))
			break;
		char	r = read_reply(frames);
		if (wanted == R_PROMPT && r == R_OK)        // it comes before the prompt
			r = read_reply(frames);
		if (r == wanted)
			return true;
		if (r == R_NONE)
			break;
		if (r != R_BUSY)
		{
			if (!error)
				error = K2_WIFI_REFUSED;
			return false;
		}
		pause(SECOND / 2);
	}
	error = K2_WIFI_NO_REPLY;
	return false;
}

bool init_wifi(void)
{
	init_flat_mem();
	packet_at = 0;
	if (!at("AT", R_OK, SECOND))
	{
		// Perhaps an earlier program left it in transparent mode.
		pause(SECOND + SECOND / 2);
		uart_print("+++");
		pause(SECOND + SECOND / 2);
		if (!at("AT", R_OK, 2 * SECOND) && !at("AT", R_OK, 2 * SECOND))
			return false;
	}
	if (!at("ATE0", R_OK, 2 * SECOND) || !at("AT+CIPMODE=0", R_OK, 2 * SECOND))
		return false;

	// An earlier program's connection or server. It is fine if there is none.
	at("AT+CIPCLOSE", R_OK, 2 * SECOND);
	if (at("AT+CIPMUX=0", R_OK, 2 * SECOND))
		return true;
	at("AT+CIPSERVER=0", R_OK, 2 * SECOND);
	at("AT+CIPCLOSE=5", R_OK, 2 * SECOND);
	return at("AT+CIPMUX=0", R_OK, 2 * SECOND);
}

bool wifi_reset(void)
{
	init_flat_mem();
	if (!at("AT+RST", R_OK, 2 * SECOND))
	{
		if (!init_wifi() || !at("AT+RST", R_OK, 2 * SECOND))
			return false;
	}
	pause(2 * SECOND);
	for (char attempt = 0; attempt < 5; attempt++)
		if (at("AT", R_OK, SECOND))
			return init_wifi();
	return false;
}

bool wifi_leave(bool forget)
{
	if (forget && !at("AT+CWAUTOCONN=0", R_OK, 2 * SECOND))
		return false;
	return at("AT+CWQAP", R_OK, 5 * SECOND);
}

static char * quote(char * to, const char * from)
{
	*to++ = '"';
	while (*from)
	{
		if (*from == '"' || *from == ',' || *from == '\\')
			*to++ = '\\';
		*to++ = *from++;
	}
	*to++ = '"';
	return to;
}

bool wifi_join(const char * ssid, const char * password, bool save)
{
	if (!*ssid || strlen(ssid) > 32 || strlen(password) > 64)
	{
		error = K2_WIFI_BAD_NAME;
		return false;
	}
	if (!at(save ? "AT+CWMODE_DEF=1" : "AT+CWMODE_CUR=1", R_OK, 2 * SECOND))
		return false;

	strcpy(command, save ? "AT+CWJAP_DEF=" : "AT+CWJAP_CUR=");
	char *	p = quote(command + 13, ssid);
	*p++ = ',';
	p = quote(p, password);
	*p = 0;
	bool	ok = at(command, R_OK, 40 * SECOND);
	memset(command, 0, sizeof(command));            // do not leave the password about
	if (ok && save)
		ok = at("AT+CWAUTOCONN=1", R_OK, 2 * SECOND);
	return ok;
}

bool wifi_network(char * ssid)
{
	network[0] = 0;
	bool	ok = at("AT+CWJAP_CUR?", R_OK, 3 * SECOND) && network[0];
	strcpy(ssid, network);
	return ok;
}

bool wifi_address(char * ip, char seconds)
{
	unsigned	start = frame_count();
	for (;;)
	{
		address[0] = 0;
		if (at("AT+CIFSR", R_OK, 3 * SECOND) && address[0] && strcmp(address, "0.0.0.0"))
		{
			strcpy(ip, address);
			return true;
		}
		if (frame_count() - start >= (unsigned)seconds * SECOND)
		{
			ip[0] = 0;
			return false;
		}
		pause(SECOND / 2);
	}
}

void tcp_buffer(void * to, unsigned size)
{
	in = (char *)to;
	in_size = size;
	in_count = 0;
}

unsigned tcp_wait(char seconds)
{
	unsigned	before = in_count, start = frame_count();
	while (!in_closed && frame_count() - start < (unsigned)seconds * SECOND)
		if (read_reply(6) == R_NONE && in_count != before)     // some came, then a pause
			break;
	return in_count;
}

bool k2_net_open(const char * kind, const char * host, unsigned port)
{
	in_count = 0;
	in_closed = false;
	packet_at = 0;
	if (strlen(host) > 128)
	{
		error = K2_WIFI_BAD_NAME;
		return false;
	}
	sprintf(command, "AT+CIPSTART=\"%s\",\"%s\",%u", kind, host, port);
	return at(command, R_OK, 25 * SECOND);
}

bool tcp_open(const char * host, unsigned port)
{
	return k2_net_open("TCP", host, port);
}

bool tcp_send(const void * data, unsigned len)
{
	const char *	p = (const char *)data;
	while (len)
	{
		unsigned	part = len > SEND_MAX ? SEND_MAX : len;
		sprintf(command, "AT+CIPSEND=%u", part);
		if (!at(command, R_PROMPT, 5 * SECOND))
			return false;
		len -= part;
		error = K2_WIFI_NO_REPLY;
		while (part--)
		{
			if (!uart_put(*p++))
				return false;
			if (!(far_peek(UART_CTRL) & RX_EMPTY))  // an answer can come before the end
				received(far_peek(UART_DATA));
		}

		// Never sent again from here on: the other side may have it already.
		char	r;
		do
			r = read_reply(90 * SECOND);     // a printer can pause while it prints
		while (r == R_OK || r == R_PROMPT || r == R_BUSY);
		if (r != R_SENT)
		{
			if (r == R_ERROR)
				error = K2_WIFI_REFUSED;
			return false;
		}
		error = K2_WIFI_OK;
	}
	return true;
}

void tcp_close(void)
{
	char	e = error;                      // of the call before: closing may fail
	at("AT+CIPCLOSE", R_OK, 5 * SECOND);
	error = e;
}

char wifi_error(void)
{
	return error;
}

const char * wifi_reply(void)
{
	return last_line;
}
