// Sound test bench: play the PSG, the SIDs and the SAM2695 from the keyboard, with
// an MP3, a WAV or a MIDI song from the SD card underneath if you like.
#include <k2.h>

#define ROOM 0x40000ul
static far_t song_data;

enum Page { PSG, SID, SYNTH, FILES };

#define OCTAVES		3               // the whole range of the keys and octaves is C3 to C7
#define PIANO		26
#define NOTHING		0xff

// Two rows of keys, as on a tracker: Z is C, and Q the C above.
static const char piano[PIANO] = {
	K2_KEY_Z, K2_KEY_S, K2_KEY_X, K2_KEY_D, K2_KEY_C, K2_KEY_V, K2_KEY_G,
	K2_KEY_B, K2_KEY_H, K2_KEY_N, K2_KEY_J, K2_KEY_M, K2_KEY_COMMA,
	K2_KEY_Q, K2_KEY_2, K2_KEY_W, K2_KEY_3, K2_KEY_E, K2_KEY_R, K2_KEY_5,
	K2_KEY_T, K2_KEY_6, K2_KEY_Y, K2_KEY_7, K2_KEY_U, K2_KEY_I
};

// Notes 48 (C3) to 96 (C7) in whole Hz, A4 = 440.
static const unsigned note_hz[49] = {
	131, 139, 147, 156, 165, 175, 185, 196, 208, 220, 233, 247,
	262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,
	523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988,
	1047, 1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976,
	2093
};

static const char * const psg_names[5] = {
	"ALL 3 TONE VOICES", "VOICE 1", "VOICE 2", "VOICE 3", "NOISE"
};
static const char * const sid_names[5] = {
	"TRIANGLE", "SAW", "PULSE, SQUARE", "PULSE, THIN", "NOISE"
};
static const K2Wave sid_waves[5] = {K2_TRIANGLE, K2_SAW, K2_PULSE, K2_PULSE, K2_NOISE};
static const char * const side_names[3] = {"BOTH", "LEFT", "RIGHT"};
static const char * const synth_names[128] = {
	"Grand Piano", "Bright Piano", "Electric Grand", "Honky-tonk", "Electric Piano 1",
	"Electric Piano 2", "Harpsichord", "Clavinet", "Celesta", "Glockenspiel",
	"Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells",
	"Dulcimer", "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ",
	"Reed Organ", "Accordion", "Harmonica", "Tango Accordion", "Nylon Guitar",
	"Steel Guitar", "Jazz Guitar", "Clean Guitar", "Muted Guitar", "Overdriven Guitar",
	"Distortion Guitar", "Guitar Harmonics", "Acoustic Bass", "Finger Bass", "Pick Bass",
	"Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
	"Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings",
	"Pizzicato Strings", "Harp", "Timpani", "String Ensemble 1", "String Ensemble 2",
	"Synth Strings 1", "Synth Strings 2", "Choir Aahs", "Voice Oohs", "Synth Voice",
	"Orchestra Hit", "Trumpet", "Trombone", "Tuba", "Muted Trumpet",
	"French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2", "Soprano Sax",
	"Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn",
	"Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder",
	"Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina",
	"Square Lead", "Saw Lead", "Calliope Lead", "Chiff Lead", "Charang Lead",
	"Voice Lead", "Fifths Lead", "Bass and Lead", "New Age Pad", "Warm Pad",
	"Polysynth Pad", "Choir Pad", "Bowed Pad", "Metallic Pad", "Halo Pad",
	"Sweep Pad", "Rain", "Soundtrack", "Crystal", "Atmosphere",
	"Brightness", "Goblins", "Echoes", "Sci-fi", "Sitar",
	"Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipe",
	"Fiddle", "Shanai", "Tinkle Bell", "Agogo", "Steel Drums",
	"Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
	"Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone",
	"Helicopter", "Applause", "Gunshot"
};

static char		page = PSG, side, octave = 1;
static char		sound[3];               // chosen on each page
static char		playing[PIANO + 1];     // voice or note each key started, or NOTHING
static bool		busy[3];                // PSG or SID voice in use
static char		scale_step, scale_wait; // the automatic scale; step 0 is off

static char		song;                   // file playing: 0 none, 1 MP3, 2 WAV, 3 MIDI
static unsigned	song_start, song_seconds;
static bool		card, mp3;

#define LIVE	15                      // MIDI channel for the keys; songs seldom use it

static void note_off(char key)
{
	char	v = playing[key];
	if (v == NOTHING)
		return;
	playing[key] = NOTHING;
	if (page == SYNTH)
	{
		midi_note(sound[SYNTH] == 128 ? 9 : LIVE, v, 0);
		return;
	}
	if (page == PSG)
		psg_tone(v, 440, 0);
	else
	{
		sid_release(v);
		sid_release(v + 3);
	}
	if (v < 3)
		busy[v] = false;
}

static void note_on(char key, char note)    // note 0 is the lowest the octave has
{
	char	s = sound[page];
	note += 12 * octave;
	note_off(key);
	if (page == SYNTH)
	{
		static const char	pans[3] = {64, 0, 127};
		if (s == 128)
		{
			note += 24;                     // C4 is the bass drum
			midi_note(9, note, 110);
		}
		else
		{
			note += 48;
			midi_instrument(LIVE, s);       // a song may have changed these
			midi_control(LIVE, 10, pans[side]);
			midi_note(LIVE, note, 110);
		}
		playing[key] = note;
		return;
	}

	char	v = 0;
	if (page == PSG && s)
	{
		v = s - 1;
		for (char i = 0; i <= PIANO; i++)   // one voice: the last key wins
			if (playing[i] == v)
				playing[i] = NOTHING;
	}
	else
	{
		while (v < 3 && busy[v])
			v++;
		if (v == 3)
			return;                         // more keys than voices
		busy[v] = true;
	}
	playing[key] = v;
	unsigned	hz = note_hz[note];
	if (page == PSG)
		psg_tone(v, v == 3 ? 4 + note % 3 : hz, 12);
	else
		for (char chip = 0; chip < 2; chip++)
			if (side != 2 - chip)
			{
				char	w = v + 3 * chip;
				sid_pulse(w, s == 3 ? 400 : 2048);
				sid_voice(w, sid_waves[s], 0, 9, 10, 6);
				sid_note(w, hz);
			}
}

static void all_off(void)
{
	scale_step = 0;
	for (char i = 0; i <= PIANO; i++)
		note_off(i);
}

static void line(char y, const char * label, const char * value)
{
	text_goto(3, y);
	text_color(K2_GREY, K2_NAVY);
	printf("%-9s", label);
	text_color(K2_WHITE, K2_NAVY);
	printf("%-24s", value);
}

static void show(void)
{
	static const char * const	tabs[4] = {"F1 PSG", "F3 SID", "F5 SAM2695", "F7 SONGS"};
	static const char * const	octaves[OCTAVES] = {"Z = C3", "Z = C4 (MIDDLE C)", "Z = C5"};

	text_clear();
	text_goto(3, 5);
	text_color(K2_YELLOW, K2_NAVY);
	puts("K2LIB SOUND TEST");
	text_goto(3, 7);
	for (char i = 0; i < 4; i++)
	{
		text_color(i == page ? K2_YELLOW : K2_GREY, K2_NAVY);
		printf("%s     ", tabs[i]);
	}
	if (page == FILES)
	{
		text_color(K2_WHITE, K2_NAVY);
		text_goto(3, 10);
		puts("1  PLAY SONG.MP3");
		puts("   2  PLAY SONG.WAV");
		puts("   3  PLAY SONG.BLOB  (MIDI, MADE BY SMF2BLOB.PY)");
		puts("   0  STOP");
		puts("\n   THE SONG KEEPS PLAYING WHILE YOU USE THE OTHER PAGES.");
	}
	else
	{
		char			s = sound[page];
		char			number[34];
		const char *	name = page == PSG ? psg_names[s] : page == SID ? sid_names[s] : "";
		if (page == SYNTH)
		{
			if (s == 128)
				name = "DRUM KIT";
			else
			{
				sprintf(number, "%d %s", s + 1, synth_names[s]);
				name = number;
			}
		}
		line(10, "SOUND", name);
		line(11, "OCTAVE", octaves[octave]);
		line(12, "SPEAKER", page == PSG || (page == SYNTH && s == 128) ? "BOTH" : side_names[side]);
		text_goto(0, 15);
		puts("     2 3   5 6 7");
		puts("    Q W E R T Y U I     HIGHER");
		puts("     S D   G H J");
		puts("    Z X C V B N M ,     LOWER");
		text_color(K2_GREY, K2_NAVY);
		puts("\n   LEFT RIGHT  SOUND       UP DOWN  OCTAVE");
		puts("   TAB  SPEAKER            SPACE  PLAY A SCALE");
	}
	text_color(K2_GREY, K2_NAVY);
	text_goto(3, 23);
	puts("STOP (ESC)  LEAVE");
	song_seconds = 0xffff;                  // show it again
}

static void status(const char * text, char n)
{
	text_goto(3, 26);
	text_color(K2_GREEN, K2_NAVY);
	printf("%-30s", "");
	text_goto(3, 26);
	printf(text, n);
}

static void stop_song(void)
{
	stop_mp3();
	if (song == 3)
		midi_stop();
	song = 0;
}

static void start_song(char which)
{
	static const char * const	names[4] = {"", "SONG.MP3", "SONG.WAV", "SONG.BLOB"};

	stop_song();
	if (!which)
	{
		status("STOPPED", 0);
		return;
	}
	if (!card)
		card = init_sd();
	if (card && !mp3)
		mp3 = init_mp3();
	// names[which], not names[3]: oscar64 v1.32.273 gets the address of names[3] wrong.
	bool	ok = which == 3
		? load_file(names[which], song_data, ROOM) && midi_play(song_data, file_size())
		: stream_mp3(names[which]);
	if (ok)
	{
		status(names[which], 0);
		song = which;
		song_start = frame_count();
		song_seconds = 0xffff;
	}
	else if (file_error() == K2_FILE_NOT_FOUND)
	{
		status("NOT ON THE CARD: ", 0);
		printf(names[which]);
	}
	else if (file_error())
		status("CARD ERROR %02x", file_error());
	else if (which == 3)
		status("NOT A SONG FILE", 0);
	else
		status("PLAYER ERROR %d", mp3_error());
}

static void update_song(void)
{
	if (!song)
		return;
	if (!(song == 3 ? midi_update() : mp3_update()))
	{
		if (song != 3 && mp3_error())
			status("PLAYER ERROR %d", mp3_error());
		else
			status("SONG FINISHED", 0);
		song = 0;
		return;
	}
	unsigned	seconds = (frame_count() - song_start) / 60;
	if (seconds != song_seconds)
	{
		song_seconds = seconds;
		text_goto(14, 26);
		text_color(K2_GREEN, K2_NAVY);
		printf("%u S ", seconds);
	}
}

static void update_scale(void)
{
	static const char	major[8] = {0, 2, 4, 5, 7, 9, 11, 12};

	if (!scale_step)
		return;
	if (scale_wait)
	{
		if (--scale_wait == 4)
			note_off(PIANO);
		return;
	}
	if (scale_step > 8)
	{
		scale_step = 0;
		return;
	}
	note_on(PIANO, major[scale_step - 1]);
	scale_step++;
	scale_wait = 22;
}

static void typed(char c)
{
	char	was = page, sounds = page == SYNTH ? 129 : 5;

	if (page == FILES)
	{
		if (c >= '0' && c <= '3')
		{
			start_song(c - '0');
			return;
		}
	}
	else if (c == ' ')
	{
		all_off();
		scale_step = 1;
		scale_wait = 0;
		return;
	}
	if (c != K2_CH_F1 && c != K2_CH_F3 && c != K2_CH_F5 && c != K2_CH_F7 &&
		(was == FILES || (c != K2_CH_LEFT && c != K2_CH_RIGHT && c != K2_CH_UP && c != K2_CH_DOWN && c != K2_CH_TAB)))
		return;                             // a piano key, or nothing

	if (was != FILES)
		all_off();
	if (c == K2_CH_F1)
		page = PSG;
	else if (c == K2_CH_F3)
		page = SID;
	else if (c == K2_CH_F5)
		page = SYNTH;
	else if (c == K2_CH_F7)
		page = FILES;
	else if (c == K2_CH_RIGHT)
		sound[was] = sound[was] + 1 == sounds ? 0 : sound[was] + 1;
	else if (c == K2_CH_LEFT)
		sound[was] = sound[was] ? sound[was] - 1 : sounds - 1;
	else if (c == K2_CH_UP && octave < OCTAVES - 1)
		octave++;
	else if (c == K2_CH_DOWN && octave)
		octave--;
	else if (c == K2_CH_TAB)
		side = side == 2 ? 0 : side + 1;
	show();
	if (song)
	{
		status(song == 1 ? "SONG.MP3" : song == 2 ? "SONG.WAV" : "SONG.BLOB", 0);
		song_seconds = 0xffff;
	}
}

int main(void)
{
	song_data = sram_alloc(ROOM);
	if (!song_data)
		return 1;
	bool	held[PIANO];

	init_text();
	init_input();
	init_psg();
	init_sid();
	init_midi();
	card = init_sd();
	mp3 = card && init_mp3();
	for (char i = 0; i <= PIANO; i++)
		playing[i] = NOTHING;
	for (char i = 0; i < PIANO; i++)
		held[i] = false;
	show();

	while (!key_down(K2_KEY_STOP))
	{
		wait_frame();
		update_song();
		input_update();
		char	c;
		while ((c = key_get()) != 0)
			typed(c);
		if (page != FILES)
			for (char i = 0; i < PIANO; i++)
			{
				bool	down = key_down(piano[i]);
				if (down != held[i])
				{
					held[i] = down;
					if (down)
						note_on(i, i < 13 ? i : i - 1);
					else
						note_off(i);
				}
			}
		update_scale();
	}
	if (page != FILES)
		all_off();
	stop_song();
	k2_reset();
	return 0;
}
