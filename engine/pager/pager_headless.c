// pager_headless.c - SDL Sopwith without a Pager, for the tests
//
// Runs the whole game, the panel's image included, with no hardware and with a
// clock of its own that only moves when the game waits. So a run is the same
// run every time, on any machine, however slow the emulator is. What these
// options count in is pictures that the game shows, the first being 0: ten in
// a second in a flight, twenty in a menu. (Where it waits and shows none,
// every fifth of a second is one.)
//
//   --frames N          stop after N pictures
//   --seconds N         or when N seconds have passed on its clock
//   --seed N            the game's random numbers start here
//   --buttons F:BUTTON[:N],..   press one at picture F, for N pictures (default 2)
//   --keys F:CODE[:N],..        the same for a USB keyboard's keys, by Linux's numbers
//   --type "STEP ..."   one after another, whatever the pictures' numbers are:
//                       BUTTON[:N]  press it, for N pictures (default 2), then
//                                   wait for two
//                       +BUTTON[:N] the same, and no wait: with the next one
//                       -N          wait N pictures
//                       .NAME       write the picture that is shown, as NAME.ppm
//                       =TEXT       a line with TEXT and the state of the game
//   --monkey SEED       press buttons at random, the same ones for a seed (and
//                       others after --restart did)
//   --after F           but not before picture F
//   --dump F,..         write what the panel is sent as DIR/frame-F.ppm, turned
//                       the way it is looked at
//   --every N           and every Nth
//   --dumpdir DIR       (default .)
//   --hash N            every N pictures, a line with a hash of the image and
//                       the state of the game
//   --sndout FILE       write what the buzzer is sent, as a WAV
//   --vibrate           a line for each time the motor runs
//   --lights            a line for each change of the lamps
//   --battery N         what the battery is said to hold
//   --realtime          the clock is the machine's (for a game over the network,
//                       where two of these have to keep time with each other)
//   --restart           after an error, or a game over the network, start again
//                       at the title, as on the Pager. What is to be pressed
//                       then is --then "STEP ..."; the pictures are counted on,
//                       and so is the time
//   --pilot N           a pilot flies, with the buttons (pager_pilot.c), and the
//                       program ends when it has won N levels (0: it flies on)
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <linux/input-event-codes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "pager.h"

static panel_image images[2];
static panel_image *panel = &images[0];
static panel_image *shown = &images[0];    // the last one that the game showed
static uint64_t vclock;                 // microseconds
static uint64_t last_picture;
static int frames;

static int opt_frames = -1, opt_seconds, opt_hash, opt_every, opt_vibrate, opt_lights;
static int opt_battery = -1, opt_realtime, opt_restart, opt_after;
static unsigned opt_monkey, opt_seed;
static const char *opt_dumpdir = ".", *opt_sndout;

static const char *script;              // what is left of --type
static const char *script_then;         // --then
static int started_again;               // this is the program after --restart did,
static uint64_t before;                 // and this long ran what was before it: the clock goes on
static int script_free;                 // the next step is not before this picture

static struct event { int at, len, code, keyboard, down; } *events;
static int nevents;
static int *dumps, ndumps;

static const char *buttons[PB_COUNT] = { "up", "down", "left", "right", "red", "green", "power" };
static const int button_codes[PB_COUNT] =
	{ KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, BTN_SOUTH, BTN_EAST, KEY_POWER };

static void die(const char *what, const char *arg)
{
	fprintf(stderr, "sopwith: %s: %s\n", what, arg);
	exit(2);
}

static int button_code(const char *name)
{
	int i;

	for (i = 0; i < PB_COUNT && strcasecmp(name, buttons[i]); i++) { }
	if (i == PB_COUNT) die("no such button", name);
	return button_codes[i];
}

static void add_event(struct event e)
{
	events = realloc(events, (nevents + 1) * sizeof(*events));
	events[nevents++] = e;
}

static void add_events(const char *arg, int keyboard)
{
	char *item, *save = NULL, *list = strdup(arg), *all = list;

	for (item = strtok_r(list, ",", &save); item; item = strtok_r(NULL, ",", &save)) {
		char name[32];
		struct event e = { 0, 2, 0, keyboard, 0 };

		if (sscanf(item, "%d:%31[^:]:%d", &e.at, name, &e.len) < 2) die("not FRAME:NAME[:FRAMES]", item);
		e.code = keyboard ? atoi(name) : button_code(name);
		add_event(e);
	}
	free(all);
}

int backend_args(int argc, char **argv)
{
	int i, n = 1;

	for (i = 1; i < argc; i++) {
		char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "", *s;

		if (!strcmp(a, "--vibrate")) { opt_vibrate = 1; continue; }
		if (!strcmp(a, "--lights")) { opt_lights = 1; continue; }
		if (!strcmp(a, "--realtime")) { opt_realtime = 1; continue; }
		if (!strcmp(a, "--restart")) { opt_restart = 1; continue; }
		if (!strcmp(a, "--frames")) opt_frames = atoi(v);
		else if (!strcmp(a, "--seconds")) opt_seconds = atoi(v);
		else if (!strcmp(a, "--seed")) opt_seed = strtoul(v, NULL, 0);
		else if (!strcmp(a, "--buttons")) add_events(v, 0);
		else if (!strcmp(a, "--keys")) add_events(v, 1);
		else if (!strcmp(a, "--type")) script = v;
		else if (!strcmp(a, "--then")) script_then = v;
		else if (!strcmp(a, "--monkey")) opt_monkey = strtoul(v, NULL, 0);
		else if (!strcmp(a, "--after")) opt_after = atoi(v);
		else if (!strcmp(a, "--pilot")) pilot_start(atoi(v));
		else if (!strcmp(a, "--hash")) opt_hash = atoi(v);
		else if (!strcmp(a, "--every")) opt_every = atoi(v);
		else if (!strcmp(a, "--battery")) opt_battery = atoi(v);
		else if (!strcmp(a, "--dumpdir")) opt_dumpdir = v;
		else if (!strcmp(a, "--sndout")) opt_sndout = v;
		else if (!strcmp(a, "--dump")) {
			for (s = v; s; s = strchr(s, ',') ? strchr(s, ',') + 1 : NULL) {
				dumps = realloc(dumps, (ndumps + 1) * sizeof(int));
				dumps[ndumps++] = atoi(s);
			}
		} else { argv[n++] = a; continue; }
		i++;
	}
	argv[n] = NULL;
	// (what was asked of the first program is done)
	if (getenv("PAGER_AGAIN")) {
		unsigned long long usec = 0;

		started_again = 1;
		sscanf(getenv("PAGER_AGAIN"), "%d %llu", &frames, &usec);
		before = vclock = last_picture = usec;
		script = script_then;
		nevents = 0;
		// (a monkey goes on, and not the same way again)
		if (opt_monkey) opt_monkey = (opt_monkey * 2654435761u + frames) | 1;
		pilot_start(-1);
	}
	return n;
}

unsigned backend_seed(void) { return opt_seed; }
int backend_restarts(void) { return opt_restart; }
int backend_battery(void) { return opt_battery; }

// ---- the clock --------------------------------------------------------------------------

static uint64_t real_usec(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000000ULL + ts.tv_nsec / 1000;
}

uint64_t backend_usec(void)
{
	static uint64_t start;

	if (!opt_realtime) return vclock;
	if (!start) start = real_usec();
	return real_usec() - start + before;
}

static void sound_until(uint64_t usec);
static void picture(void);

void backend_sleep(unsigned usec)
{
	if (opt_realtime) {
		struct timespec ts = { usec / 1000000, usec % 1000000 * 1000 };

		nanosleep(&ts, NULL);
	} else
		vclock += usec;
	sound_until(backend_usec());
	// (the game waits, and shows nothing)
	if (backend_usec() - last_picture >= 200000) picture();
	if (opt_seconds && backend_usec() >= (uint64_t)opt_seconds * 1000000) exit(0);
}

// ---- pictures ---------------------------------------------------------------------------

static unsigned hash_image(void)
{
	const uint8_t *p = (const uint8_t *)*shown;
	unsigned h = 2166136261u;
	size_t i;

	for (i = 0; i < sizeof(*shown); i++) h = (h ^ p[i]) * 16777619u;
	return h;
}

// as it is looked at: 480 wide, 222 high
static void dump(const char *name)
{
	char path[600];
	FILE *f;
	int x, y;

	snprintf(path, sizeof(path), "%s/%s.ppm", opt_dumpdir, name);
	f = fopen(path, "wb");
	if (!f) die("cannot write", path);
	fprintf(f, "P6\n%d %d\n255\n", SEEN_W, SEEN_H);
	for (y = 0; y < SEEN_H; y++)
		for (x = 0; x < SEEN_W; x++) {
			unsigned c = (*shown)[x][SEEN_H - 1 - y];
			unsigned r = c >> 11, g = c >> 5 & 63, b = c & 31;

			fputc(r << 3 | r >> 2, f);
			fputc(g << 2 | g >> 4, f);
			fputc(b << 3 | b >> 2, f);
		}
	fclose(f);
}

static void picture(void)
{
	char name[64];
	int i, want = opt_every && frames % opt_every == 0;

	last_picture = backend_usec();
	for (i = 0; i < ndumps; i++) want |= dumps[i] == frames;
	if (want) {
		snprintf(name, sizeof(name), "frame-%05d", frames);
		dump(name);
	}
	if (opt_hash && frames % opt_hash == 0)
		printf("%d %08x %s\n", frames, hash_image(), pager_state());
	frames++;
	if (opt_frames >= 0 && frames >= opt_frames) exit(0);
}

panel_image *backend_frame(void) { return panel; }

void backend_present(void)
{
	shown = panel;
	picture();
	// (as on the Pager: the next is drawn into another image, with an old picture in it)
	panel = panel == &images[0] ? &images[1] : &images[0];
}

// ---- buttons ----------------------------------------------------------------------------

static unsigned monkey_next(void)
{
	opt_monkey ^= opt_monkey << 13;
	opt_monkey ^= opt_monkey >> 17;
	opt_monkey ^= opt_monkey << 5;
	return opt_monkey;
}

static void step(void)
{
	char word[64], name[32];
	int n = 0, len = 2, with_next;

	while (script && frames >= script_free) {
		while (*script == ' ') script++;
		if (!*script || sscanf(script, "%63s%n", word, &n) < 1) {
			script = NULL;
			return;
		}
		script += n;
		if (word[0] == '-') script_free = frames + atoi(word + 1);
		else if (word[0] == '.') dump(word + 1);
		else if (word[0] == '=') printf("%s %d %08x %s\n", word + 1, frames, hash_image(), pager_state());
		else {
			with_next = word[0] == '+';
			len = 2;
			if (sscanf(word + with_next, "%31[^:]:%d", name, &len) < 1) die("not a step", word);
			add_event((struct event){ frames, len, button_code(name), 0, 0 });
			if (!with_next) script_free = frames + len + 2;
		}
	}
}

void backend_poll(void)
{
	static int polled = -1;
	int i;

	if (polled == frames) return;
	polled = frames;
	step();
	pilot_picture(frames);
	if (opt_monkey && frames >= opt_after && frames % 2 == 0) {
		unsigned r = monkey_next();

		if (r % 3 == 0)
			add_event((struct event){ frames, 1 + r / 3 % 9, button_codes[r / 27 % PB_COUNT], 0, 0 });
		// (Power, held, now and then: the menu)
		if (r % 97 == 0) add_event((struct event){ frames, 14, KEY_POWER, 0, 0 });
	}
	for (i = 0; i < nevents; i++) {
		struct event *e = &events[i];

		if (!e->down && frames >= e->at && frames < e->at + e->len) {
			e->down = 1;
			pager_event(e->keyboard, e->code, 1);
		} else if (e->down && frames >= e->at + e->len) {
			pager_event(e->keyboard, e->code, 0);
			events[i--] = events[--nevents];
		}
	}
}

// ---- motor, lamps, buzzer ---------------------------------------------------------------

void backend_vibrate(int ms)
{
	if (opt_vibrate) printf("vibrate %d at %d\n", ms, frames);
}

void backend_lights(const uint16_t pad[4], int green, int red)
{
	static int was = -1;
	int now = pad[0] | green << 12 | red << 13;

	if (now == was) return;
	was = now;
	if (opt_lights) printf("lights pad=%03x green=%d red=%d at %d\n", pad[0], green, red, frames);
}

static FILE *wav;
static int sound_on;
static uint64_t sound_at;               // how far the sound has been made, in samples

static void put32(FILE *f, unsigned v) { fputc(v, f); fputc(v >> 8, f); fputc(v >> 16, f); fputc(v >> 24, f); }

static void wav_header(unsigned bytes)
{
	fseek(wav, 0, SEEK_SET);
	fwrite("RIFF", 1, 4, wav); put32(wav, 36 + bytes);
	fwrite("WAVEfmt ", 1, 8, wav); put32(wav, 16); put32(wav, 1 | 1 << 16);
	put32(wav, SND_RATE); put32(wav, SND_RATE * 2); put32(wav, 2 | 16 << 16);
	fwrite("data", 1, 4, wav); put32(wav, bytes);
}

// The buzzer takes a period every 8 ms of the clock.
static void sound_until(uint64_t usec)
{
	int16_t out[SND_PERIOD];

	if (!sound_on) return;
	usec -= before;
	while ((sound_at + SND_PERIOD) * 1000000 / SND_RATE <= usec) {
		pager_sound_period(out);
		if (wav) fwrite(out, sizeof(out), 1, wav);
		sound_at += SND_PERIOD;
	}
}

int backend_sound_init(void)
{
	sound_on = 1;
	if (opt_sndout && !wav) {
		wav = fopen(opt_sndout, "wb");
		if (!wav) die("cannot write", opt_sndout);
		wav_header(0);
	}
	return 0;
}

void backend_sound_exit(void)
{
	if (!wav) return;
	wav_header((unsigned)sound_at * 2);
	fclose(wav);
	wav = NULL;
}

void backend_init(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (started_again) printf("again at %d\n", frames);
}

void backend_exit(void) { }

// (the next one counts on: pictures, and time)
void backend_again(void)
{
	char n[48];

	snprintf(n, sizeof(n), "%d %llu", frames, (unsigned long long)backend_usec());
	setenv("PAGER_AGAIN", n, 1);
}
