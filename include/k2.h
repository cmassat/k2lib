// k2lib -- F256K2 (Core2x, 65816) library for oscar64. See README.md.
#ifndef K2_H
#define K2_H

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

// Memory layout. $1F00-$1FFF is the top of the native stack, $2000-$3FFF the
// driver. The program stops at $C000: until init_flat_mem() runs,
// $C000-$DFFF is I/O and startup would clear variables into it.
#pragma section(k2drv, 0)
#pragma region(k2drv, 0x2000, 0x4000, , , {k2drv})
#pragma section(startup, 0)
#pragma region(startup, 0x4000, 0x4080, , , {startup})
#pragma region(main, 0x4080, 0xc000, , , {code, data, bss, heap, stack})
#pragma region(zeropage, 0x00c0, 0x00e0, , , {zeropage})

typedef unsigned long far_t;        // 24-bit address

enum K2Color
{
	K2_BLACK, K2_CYAN, K2_ORANGE, K2_WHITE, K2_RED,
	K2_GREEN, K2_YELLOW, K2_BLUE, K2_GREY, K2_NAVY
};

// Setup. Each call performs the ones before it if they have not run yet.
void init_native_mode(void);        // 65816 native mode, larger stack
void init_flat_mem(void);           // 24-bit RAM and I/O, frame interrupt
void init_text(void);               // 80 x 60 text screen, cleared

// Flat memory. Needs init_flat_mem().
void far_read(void * dst, far_t src, unsigned len);
void far_write(far_t dst, const void * src, unsigned len);
void far_fill(far_t dst, char value, unsigned len);
// Flat RAM to flat RAM, any length. If the two overlap, dst must be below src.
// For C variables use far_read and far_write: the compiler cannot see this one
// touch them.
void far_copy(far_t dst, far_t src, unsigned long len);
char far_peek(far_t addr);
void far_poke(far_t addr, char value);

// CPU storage above the text planes. Up to 32 live blocks, uninitialized.
// Returns 0 on failure. Use far_* to access the bytes, not a C pointer.
far_t sram_alloc(unsigned long bytes);
// Sprite, tile and map storage. Rounded up to 64 bytes. Same 32-block limit.
far_t gfx_alloc(unsigned long bytes);
void sram_free(far_t block);         // ignores 0 and unknown addresses

// I/O registers by their documented $C000-$DFFF address and I/O page (0-7).
// Never use a C pointer for these: in flat mode $C000-$DFFF is RAM.
char io_read(char page, unsigned addr);
void io_write(char page, unsigned addr, char value);

// Text. Needs init_text().
void text_char(char c);
void text_print(const char * str);
void text_goto(char x, char y);
void text_color(char fg, char bg);
void text_clear(void);

// 60 Hz frame counter, started by init_flat_mem().
unsigned frame_count(void);
void wait_frame(void);

// SD card files: FAT32, one file at a time, in the current folder.
// Long names work, up to 52 characters; case is ignored.
enum K2FileError
{
	K2_FILE_OK,
	K2_FILE_NO_CARD_DATA,       // sector 0 could not be read
	K2_FILE_NO_VOLUME_DATA,     // the volume's first sector could not be read
	K2_FILE_NOT_FAT32,
	K2_FILE_NOT_FOUND = 5,
	K2_FILE_READ_ERROR,
	K2_FILE_TOO_BIG,
	K2_FILE_NOT_OPEN,
	K2_FILE_NOT_PICTURE,        // unsupported picture format or size
	K2_FILE_WRITE_ERROR,
	K2_FILE_CARD_FULL,
	K2_FILE_BAD_NAME,           // not a name that a file can have
	K2_FILE_LOCKED,             // read-only, or a folder
	K2_FILE_BUSY,               // finish_file() must come first
	K2_FILE_NO_MEMORY,          // no SRAM block for the image
	K2_FILE_CARD = 0x10         // plus the step (1-9) the card stopped at
};

bool init_sd(void);                 // copies the file module to $C000
bool open_file(const char * name);  // closes the file already open, if any
unsigned read_file(void * dst, unsigned len);
unsigned long read_file_far(far_t dst, unsigned long len);
void close_file(void);
unsigned long file_size(void);      // of the last file opened
char file_error(void);              // K2FileError of the last failure
// Whole file to flat RAM. Nothing is written if it is larger than max.
bool load_file(const char * name, far_t dst, unsigned long max);

// Folders. Files are opened and written in the current one, at first the main folder.
// These calls close the open file, and end MP3 music.
struct K2DirEntry                   // 64 bytes
{
	char			name[53];       // cut short if it is longer
	char			length;
	char			attr;           // K2_DIR_... bits
	char			reserved;
	unsigned long	size, cluster;
};

enum K2DirAttr
{
	K2_DIR_READ_ONLY = 0x01, K2_DIR_HIDDEN = 0x02, K2_DIR_SYSTEM = 0x04, K2_DIR_FOLDER = 0x10
};

bool change_dir(const char * path); // "MUSIC", "..", "/", "/MUSIC/LOUD". Fails: stays
// The current folder's entries, as K2DirEntry, to flat RAM. Returns how many; for 0,
// ask file_error() whether it is empty. Nothing is written if they need more than max.
unsigned load_dir(far_t dst, unsigned long max);

// Writing. Closes the open file and ends MP3 music, too. A file appears, or replaces
// the old one of its name, only when finish_file() returns true; until then, no other
// file can be opened.
bool save_file(const char * name, far_t src, unsigned long len);    // all in one call
bool create_file(const char * name);
bool write_file(const void * src, unsigned len);
bool write_file_far(far_t src, unsigned long len);
bool finish_file(void);             // call it after a failed write as well
bool delete_file(const char * name);    // not a folder

// MP3 and WAV playback from the SD card through the VS1053b. Call
// mp3_update() at least every 4 frames (15 times a second), or playback falls
// behind. WAV: 16-bit, at most 22,050 Hz stereo; CD quality is too fast for the
// 6 MHz core. Playing uses the one open file: open_file() or load_file() ends it.
bool init_mp3(void);                // needs init_sd(); module goes to $0200
bool stream_mp3(const char * name); // start; false: see file_error, mp3_error
bool mp3_update(void);              // true until the end of the file
void stop_mp3(void);
// 0 none, 1 codec, 2 chip busy, 3 FIFO stayed full, 4 FIFO stuck, 5 card read
char mp3_error(void);

// Built-in keyboard, PS/2 keyboard (US layout) and joysticks; both keyboards
// work at once. Call input_update() once per frame. Needs init_flat_mem() and
// core 02020112 or newer.
void init_input(void);
void input_update(void);

// Next key typed, or 0: ASCII with Shift, Caps Lock and Ctrl applied (Ctrl-A
// is 1), or one of these. Keys do not repeat; use key_down() for that.
char key_get(void);
enum K2KeyCode
{
	K2_CH_BACKSPACE = 8, K2_CH_TAB = 9, K2_CH_RETURN = 13, K2_CH_STOP = 27,
	K2_CH_DELETE = 127,
	K2_CH_UP = 0x80, K2_CH_DOWN, K2_CH_LEFT, K2_CH_RIGHT, K2_CH_HOME,
	K2_CH_F1, K2_CH_F2, K2_CH_F3, K2_CH_F4,     // even ones with Shift
	K2_CH_F5, K2_CH_F6, K2_CH_F7, K2_CH_F8
};

// Is a key held right now? For games. Several can be held at once.
bool key_down(char key);
enum K2Key
{
	K2_KEY_DELETE, K2_KEY_RETURN, K2_KEY_LEFT, K2_KEY_F7,
	K2_KEY_F1, K2_KEY_F3, K2_KEY_F5, K2_KEY_UP,
	K2_KEY_3, K2_KEY_W, K2_KEY_A, K2_KEY_4,
	K2_KEY_Z, K2_KEY_S, K2_KEY_E, K2_KEY_LSHIFT,
	K2_KEY_5, K2_KEY_R, K2_KEY_D, K2_KEY_6,
	K2_KEY_C, K2_KEY_F, K2_KEY_T, K2_KEY_X,
	K2_KEY_7, K2_KEY_Y, K2_KEY_G, K2_KEY_8,
	K2_KEY_B, K2_KEY_H, K2_KEY_U, K2_KEY_V,
	K2_KEY_9, K2_KEY_I, K2_KEY_J, K2_KEY_0,
	K2_KEY_M, K2_KEY_K, K2_KEY_O, K2_KEY_N,
	K2_KEY_MINUS, K2_KEY_P, K2_KEY_L, K2_KEY_CAPS,
	K2_KEY_PERIOD, K2_KEY_SEMICOLON, K2_KEY_LBRACKET, K2_KEY_COMMA,
	K2_KEY_EQUALS, K2_KEY_RBRACKET, K2_KEY_QUOTE, K2_KEY_HOME,
	K2_KEY_RSHIFT, K2_KEY_ALT, K2_KEY_TAB, K2_KEY_SLASH,
	K2_KEY_1, K2_KEY_BACKSPACE, K2_KEY_CTRL, K2_KEY_2,
	K2_KEY_SPACE, K2_KEY_FOENIX, K2_KEY_Q, K2_KEY_STOP,
	K2_KEY_DOWN, K2_KEY_RIGHT,
	// PS/2 keyboard only
	K2_KEY_BACKSLASH, K2_KEY_GRAVE,
	K2_KEY_F2, K2_KEY_F4, K2_KEY_F6, K2_KEY_F8,
	K2_KEY_COUNT
};

// Joystick port 0 or 1 as of the last input_update(); a set bit is pressed.
char joy_state(char port);
enum K2Joy
{
	K2_JOY_UP = 1, K2_JOY_DOWN = 2, K2_JOY_LEFT = 4, K2_JOY_RIGHT = 8,
	K2_JOY_BUTTON0 = 16, K2_JOY_BUTTON1 = 32, K2_JOY_BUTTON2 = 64
};

// PS/2 mouse, alone or on a Y cable with a PS/2 keyboard. Needs init_input() and
// input_update() once per frame, which also moves the pointer. Positions are in
// bitmap coordinates, 0-319 and 0-239. A text character is 4 x 4 of those.
void mouse_show(bool on);           // the pointer, an arrow
bool mouse_found(void);             // from about 12 frames after init_input()
void mouse_move(int x, int y);
int mouse_x(void);
int mouse_y(void);
bool mouse_down(char button);       // held
bool mouse_clicked(char button);    // pressed since the input_update() before
enum K2Mouse
{
	K2_MOUSE_LEFT = 1, K2_MOUSE_RIGHT = 2, K2_MOUSE_MIDDLE = 4
};

// Bitmap graphics: 320 x 240, one byte per pixel, 256 colours. (0,0) is the top
// left; some monitors hide about 8 pixels at the edges. Everything is clipped.
// Colours 0-9 are the K2Color names; the rest are K2_RGB() and K2_GRAY().
#define K2_BITMAP	0x040000ul      // pixels, to $052BFF
#define K2_WIDTH	320
#define K2_HEIGHT	240
#define K2_RGB(r, g, b)	((char)(16 + 36 * (r) + 6 * (g) + (b)))    // each 0-5
#define K2_GRAY(n)		((char)(232 + (n)))                     // 0-23

#define K2_BITMAP_BYTES 76800ul
// After init_sd(), load a 320 x 200 or 320 x 240 indexed image.
// Raw pixels only, no header or palette. The filename extension is ignored.
// Output only: free an existing image before reusing the variable.
// Failure gives a zero handle and sets file_error().
typedef far_t Bitmap;
bool bitmap_load(Bitmap * out, const char * name);
char bitmap_get_pixel(Bitmap image, int x, int y);  // 0 outside the image
bool bitmap_set_pixel(Bitmap image, int x, int y, char color);
bool bitmap_display(Bitmap image);  // after init_bitmap(), centered vertically

// Off-screen storage for pixels only. Save before restoring. The copy calls
// return false for an invalid or undersized block. Use after init_bitmap().
far_t bitmap_alloc(void);           // 0 on failure
bool bitmap_save(far_t block);
bool bitmap_restore(far_t block);
void bitmap_free(far_t block);

void init_bitmap(void);             // standard colours, black screen
void show_bitmap(void);             // switch to the bitmap, contents kept
void show_text(void);               // back to text, contents kept

void set_palette(char color, char r, char g, char b);
void bitmap_clear(char color);
void bitmap_pixel(int x, int y, char color);
char bitmap_get(int x, int y);      // 0 outside the screen
void bitmap_line(int x0, int y0, int x1, int y1, char color);
void bitmap_box(int x, int y, int w, int h, char color);    // filled
void bitmap_frame(int x, int y, int w, int h, char color);  // outline

// Picture made by tools/mkpic.py. It replaces the colours as well.
bool load_picture(const char * name);

// Sprites: 0 to 127, square, 8, 16, 24 or 32 pixels wide, over the bitmap and in
// the same coordinates. Pixels are one byte each, row by row, in the bitmap's
// colours; 0 is see-through. Allocate pixels with gfx_alloc(size * size).

void sprite_image(char n, far_t pixels, char size);
void sprite_move(char n, int x, int y);     // top left; may be off the screen
void sprite_flip(char n, bool across, bool down);   // mirror left-right, top-bottom
void sprite_show(char n);
void sprite_hide(char n);
bool sprites_touch(char a, char b);         // both shown, and squares overlap
// While on, the calls above only take notes, and sprites_flush() shows them all at
// once: faster for many sprites, and the game can move them at any time.
void sprites_batch(bool on);
void sprites_flush(void);                    // right after wait_frame()

// Writes to VICKY while it draws, from an interrupt: the sprites, the background
// colour ($F0100D: B, G, R) and tile_set addresses can change partway down the
// screen. Tile map positions cannot: VICKY reads those once per frame.
struct K2Line
{
	int				row;            // two for each line; -1 ends the list
	unsigned		reg;
	const void *	data;
	char			len, half;      // half: $40 for the registers of sprites 64-127
};

// Lines 0 (just before the picture) to 239, in order, and 1 to 255 bytes each. The data is read when the
// line comes, so it must stay where it is.
void line_write(K2Line * at, char line, far_t reg, const void * data, char len);
void line_end(K2Line * at);
void lines_show(const K2Line * list);       // every frame from the next; 0: stop

// More sprites than the hardware has: a crowd uses each hardware sprite again
// further down. Every frame add them all, in any order, then crowd_show().
#define CROWD_MAX	192
enum K2Flip
{
	K2_FLIP_ACROSS = 1, K2_FLIP_DOWN = 2
};

void crowd_use(char first, char count);     // these hardware sprites; not for sprite_ calls
bool crowd_add(int x, int y, far_t pixels, char size, char flip);   // false: full
// Show them from the next frame, with the writes in `lines` too (or 0). Returns how
// many had to be left out: too many near the same height. Uses lines_show().
char crowd_show(const K2Line * lines);

// Tile maps: 0 is in front of 1, both are in front of the bitmap and behind the
// sprites. Tiles are 8 x 8 pixels, 64 bytes each, colour 0 see-through, 256 to a
// set. A map is w x h cells (at least 40 x 30, at most 255 each way) of two
// bytes: tile + 256 * set. Use gfx_alloc for tiles and maps. Hardware reads
// two bytes before cells, so allocate 2ul * w * h + 2 and pass cells + 2.

void tile_set(char set, far_t pixels);      // set 0-7
void tilemap_show(char map, far_t cells, int w, int h);     // map 0 or 1
void tilemap_hide(char map);
void tilemap_fill(char map, unsigned cell);
void tilemap_put(char map, int x, int y, unsigned cell);
unsigned tilemap_get(char map, int x, int y);   // 0 outside the map
// The map pixel for the top left of the screen: 0 to 8 * w - 320, 8 * h - 240.
void tilemap_scroll(char map, int x, int y);

// PSG sound: voices 0 to 2 are tones, voice 3 is noise. Works alongside MP3.
struct K2Note
{
	unsigned	hz;                 // 110 and up; for noise 0-7, 4 to 6 are hiss
	char		volume;             // 0 silent to 15
	char		frames;             // 0 ends the list
};

void init_psg(void);                // all voices silent
void psg_tone(char voice, unsigned hz, char volume);    // until changed
void psg_play(char voice, const K2Note * notes);        // the list must stay in memory
void psg_update(void);              // once per frame, plays the lists

// SAM2695 General MIDI synth. Channels are 0 to 15; 9 is always drums. Notes and
// velocities are 0 to 127, middle C is 60. Works alongside MP3 and PSG.

void init_midi(void);               // all quiet, every channel a piano
void midi_instrument(char channel, char program);   // 0 piano, 40 violin, 56 trumpet...
void midi_note(char channel, char note, char velocity);     // velocity 0 ends the note
void midi_control(char channel, char control, char value);  // 7 volume, 10 pan
void midi_send(char b);             // one raw MIDI byte

// Songs made from .mid files by tools/smf2blob.py and loaded to flat RAM.
bool midi_play(far_t song, unsigned long size);     // false if it is not a song
bool midi_update(void);             // once per frame; false when the song has ended
void midi_stop(void);

// Two SIDs: voices 0 to 2 are the left one, 3 to 5 the right one. Works alongside
// MP3, PSG and MIDI.
enum K2Wave
{
	K2_TRIANGLE = 0x10, K2_SAW = 0x20, K2_PULSE = 0x40, K2_NOISE = 0x80
};

void init_sid(void);                // silent, full volume, no filter, stereo
// Attack, decay and release are speeds, sustain is a level; all 0 to 15.
void sid_voice(char voice, K2Wave wave, char attack, char decay, char sustain, char release);
void sid_pulse(char voice, unsigned width);     // 0 to 4095; init_sid sets 2048, square
void sid_note(char voice, unsigned hz);         // start, up to 3700 Hz
void sid_pitch(char voice, unsigned hz);        // change it without starting again
void sid_release(char voice);                   // let it fade
void sid_write(char chip, char reg, char value);    // any register, chip 0 or 1

// YMF262 (OPL3) FM synth: 18 voices, 0 to 17. Works alongside all of the above.
// A voice is two operators: the modulator bends the carrier, which is what you
// hear. Each has five register values, in the usual order of AdLib instruments:
struct K2OplVoice
{
	char	modulator[5];           // $20 multiplier, $40 level, $60 attack and
	char	carrier[5];             // decay, $80 sustain and release, $E0 waveform
	char	feedback;               // $C0
};

void init_opl(void);                // all quiet, every voice a simple piano
void opl_voice(char voice, const K2OplVoice * sound);
void opl_note(char voice, unsigned hz);     // start, up to 6200 Hz
void opl_pitch(char voice, unsigned hz);    // change it without starting again
void opl_release(char voice);               // let it fade
void opl_write(unsigned reg, char value);   // any register, 0 to $1FF

// VGM songs for the OPL2 or OPL3, loaded to flat RAM. Needs init_opl(). The song has
// the whole chip: leave the opl_ calls alone until it ends, then set voices again.
bool vgm_play(far_t song, unsigned long size, bool loop);   // false if it is not one
bool vgm_update(void);              // once per frame; false when the song has ended
void vgm_stop(void);

// WizFi360 Wi-Fi module. These calls wait for the module, a join for up to 40 seconds.
// false: see wifi_error().
enum K2WifiError
{
	K2_WIFI_OK,
	K2_WIFI_TIMEOUT,            // joining: the network did not answer
	K2_WIFI_PASSWORD,           // joining: wrong password
	K2_WIFI_NOT_FOUND,          // joining: no such network in range
	K2_WIFI_FAILED,             // joining: anything else
	K2_WIFI_NO_REPLY,           // from the module
	K2_WIFI_REFUSED,            // the module said ERROR; or nothing answers at that address
	K2_WIFI_BAD_NAME            // empty, or too long
};

bool init_wifi(void);               // ends any connection, stays on the network
bool wifi_reset(void);              // restart the module; it then joins its saved network
// Leave the network. The module joins it again at the next reset or power-on, unless
// forget is true. The password stays in the module until another one is saved.
bool wifi_leave(bool forget);
// Name up to 32 characters, password up to 64, "" for none. save: also join it at
// every power-on.
bool wifi_join(const char * ssid, const char * password, bool save);
bool wifi_network(char * ssid);     // to 33 bytes; false: not on a network
// The K2's address, to 16 bytes. After a reset it takes some seconds: wait up to so many.
bool wifi_address(char * ip, char seconds);
char wifi_error(void);              // K2WifiError of the last call
const char * wifi_reply(void);      // the module's last line, for error messages

// One TCP connection at a time. What comes back is thrown away, unless there is a buffer.
bool tcp_open(const char * host, unsigned port);    // address or name
bool tcp_send(const void * data, unsigned len);
void tcp_close(void);
// Receiving: from now on what comes in goes to this buffer, which must stay where it is
// until tcp_buffer(0, 0). tcp_open() empties it, and what does not fit is lost.
void tcp_buffer(void * to, unsigned size);
// Wait until more has come in, the other side hangs up, or the time is over. Returns how
// many bytes are in the buffer in all.
unsigned tcp_wait(char seconds);

// Printing on a network printer that knows IPP Everywhere, as most made since 2015 do. Needs
// init_wifi() and an address. The page is a picture made here, so no printer fonts:
// 80 columns on A4 and Letter, in the K2's font. Calls send as they go; false: failed,
// and so will all others until ipp_close(). Do not pause for long within a page.
enum K2IppError
{
	K2_IPP_OK,
	K2_IPP_WIFI,                // see wifi_error()
	K2_IPP_NO_ANSWER,           // it connected, but said nothing useful
	K2_IPP_NOT_IPP,             // the answer is an HTTP error: ipp_status() is its number
	K2_IPP_FORMAT,              // it does not take PWG raster at 300 or 600 dots per inch
	K2_IPP_REFUSED              // ipp_status() is the IPP status, such as $0507: busy
};

// Asks the network for printers, which takes about 5 seconds. Returns how many it put in
// the list: only those that ipp_open() can print on. 0: none, or see ipp_error().
typedef struct K2Printer
{
	char	name[48];           // "Brother HL-L2460DW"
	char	address[24];        // for ipp_open()
	bool	color;
} K2Printer;
char ipp_find(K2Printer * list, char max);

// Asks the printer about paper, colour and resolution. "192.168.1.100", or with ":port".
// color false: greys, which are half as many bytes. A black printer gets greys anyway.
bool ipp_open(const char * printer, bool color);
void ipp_size(char size);           // of whole lines: 1 (80 columns) to 8 (10)
void ipp_color(char r, char g, char b);     // of whole lines, 0-255 each
bool ipp_text(const char * text);   // \n ends a line, \f a page. Long lines wrap
bool ipp_bitmap(char size);         // with its colours. 6 is as wide as the text, 1 the smallest
bool ipp_page(void);                // end the page, if there is one
bool ipp_close(void);               // end the job. true: the printer has accepted it
char ipp_error(void);               // K2IppError
unsigned ipp_status(void);

// Restart the K2, for leaving a program. Does not return.
void k2_reset(void);

void k2_halt(void);

// Formatted output, at most 511 characters per call (not checked).
void k2_printf(const char * fmt, ...);
void k2_puts(const char * str);

// The stock versions call a C64 ROM or reset the stack pointer to page 0.
#define printf	k2_printf
#define puts	k2_puts
#define putchar	text_char
#define exit(n)	k2_halt()
#define abort()	k2_halt()

#include "k2_sources.h"         // in src/: the files to compile with it

#endif
