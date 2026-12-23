// MP3 and WAV on the VS1053b, through the driver in src/audio.
#include "k2_internal.h"

static const char k2_mp3_module[] = {
#embed "k2mp3.bin"
};

static bool	k2_mp3_loaded;      // the jump table at $0200 exists
static char	k2_mp3_status;

static __noinline void mp3_call_init(void)		{ __asm volatile { jsr 0x0200 } }
static __noinline void mp3_call_start(void)		{ __asm volatile { jsr 0x0203 } }
static __noinline void mp3_call_update(void)	{ __asm volatile { jsr 0x0206 } }
static __noinline void mp3_call_stop(void)		{ __asm volatile { jsr 0x0209 } }

bool init_mp3(void)
{
	if (!k2_sd_loaded)
		return false;
	far_write(0x0200ul, k2_mp3_module, sizeof(k2_mp3_module));
	k2_mp3_loaded = true;
	mp3_call_init();
	k2_mp3_status = bargs.b[1];
	return k2_mp3_status == 0;
}

bool stream_mp3(const char * name)
{
	if (!k2_mp3_loaded)
		return false;
	stop_mp3();
	if (!open_file(name))
		return false;
	mp3_call_start();
	k2_mp3_status = bargs.b[1];
	return bargs.b[0] != 0;
}

bool mp3_update(void)
{
	if (!k2_mp3_loaded)
		return false;
	mp3_call_update();
	k2_mp3_status = bargs.b[1];
	return bargs.b[0] != 0;
}

void stop_mp3(void)
{
	if (!k2_mp3_loaded)
		return;
	mp3_call_stop();
	k2_mp3_status = bargs.b[1];
}

char mp3_error(void)
{
	return k2_mp3_status;
}
