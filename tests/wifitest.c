// The Wi-Fi calls against the made-up module in run_emu.py. It sends nothing useful on a
// K2: the network, its password and the host exist only there.
#include <k2.h>
#include <string.h>

static const char name[] = "My \"Net\", a\\b", right[] = "pa,ss\"w\\rd";
static bool	passed = true;

static void check(const char * what, bool ok)
{
	printf("%s %s\n", ok ? "ok  " : "BAD ", what);
	if (!ok)
	{
		printf("     error %d, module said %s\n", wifi_error(), wifi_reply());
		passed = false;
	}
}

static char	data[5000];

int main(void)
{
	char	ssid[33], ip[16];
	init_text();
	if (!init_wifi())
	{
		printf("NO MODULE: ERROR %d\n", wifi_error());
		return 1;
	}
	check("init from transparent mode, with a server on", true);
	check("network name", wifi_network(ssid) && !strcmp(ssid, name));
	check("address", wifi_address(ip, 0) && !strcmp(ip, "192.168.1.42"));

	check("leave", wifi_leave(false));
	check("no network", !wifi_network(ssid) && !ssid[0]);
	check("no address", !wifi_address(ip, 1) && !ip[0]);
	check("reset joins again", wifi_reset() && wifi_address(ip, 10));
	check("leave and forget", wifi_leave(true));
	check("reset does not join", wifi_reset() && !wifi_network(ssid));

	check("unknown network", !wifi_join("nowhere", right, true) && wifi_error() == K2_WIFI_NOT_FOUND);
	check("wrong password", !wifi_join(name, "wrong", true) && wifi_error() == K2_WIFI_PASSWORD);
	check("empty name", !wifi_join("", "", true) && wifi_error() == K2_WIFI_BAD_NAME);
	check("name too long", !wifi_join("123456789012345678901234567890123", "", true) && wifi_error() == K2_WIFI_BAD_NAME);
	check("join for now", wifi_join(name, right, false) && wifi_error() == K2_WIFI_OK);
	check("forgotten by a reset", wifi_reset() && !wifi_network(ssid));
	check("join and save", wifi_join(name, right, true));
	check("kept by a reset", wifi_reset() && wifi_network(ssid));

	for (unsigned i = 0; i < sizeof(data); i++)
		data[i] = i * 7;
	check("send while closed", !tcp_send(data, 1) && wifi_error() == K2_WIFI_REFUSED);
	check("nobody answers", !tcp_open("192.168.1.100", 9100) && wifi_error() == K2_WIFI_REFUSED);
	check("connect", tcp_open("192.168.1.100", 9100));
	check("send 5000 bytes", tcp_send(data, sizeof(data)));
	tcp_close();
	puts(passed ? "WIFITEST PASSED" : "WIFITEST FAILED");
	return 0;
}
