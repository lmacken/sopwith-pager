// pager_video.c - the game's picture -> the panel's (in place of sdl/video.c and sdl/timer.c)
//
// The game draws four colours, a byte for a dot, 200 rows. The panel takes
// RGB565, a quarter turn round: a row of it is a column of the picture, read
// from the bottom up. Both backends go through here, so what the tests look
// at is what the panel is sent.
//
// How wide the picture is changes as the game goes. The title and the menus
// are made for 320 columns, and are drawn so, in the middle of the panel. A
// flight is drawn 480 wide, which is all there is, unless the setting says
// otherwise. The game says which is coming: its SCR_WDTH is pager_width here
// (src/sw.h), a wipe of the picture makes that 320 (src/video.c), and the
// start of a flight's picture what the setting says (src/swgrpha.c).
//
// Under the picture a line says what the buttons do, where it is not a flight.
//
// The palettes are those of sdl/video.c.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "font.h"
#include "sw.h"
#include "swmain.h"
#include "swsound.h"
#include "swtext.h"
#include "timer.h"
#include "video.h"
#include "pager.h"

// ---- the clock -------------------------------------------------------------------------

// The game asks for the time a few times a turn, and waits by going to sleep.
// In a few places it waits by asking again and again: there it is put to
// sleep, a millisecond at a time. (The tests' clock only moves in a sleep.)
#define ASKED_TOO_OFTEN 2000

static uint64_t stood_still;            // microseconds that the game's clock was stopped for
static uint64_t stopped_at;
static int stopped, asked;

void video_pause(int on)
{
	if (on && !stopped) stopped_at = backend_usec();
	if (!on && stopped) stood_still += backend_usec() - stopped_at;
	stopped = on;
}

void Timer_Init(void) { }

int Timer_GetMS(void)
{
	if (++asked > ASKED_TOO_OFTEN) {
		input_poll();
		backend_sleep(1000);
	}
	// (never 0, which the game takes for "not yet")
	return (int)(((stopped ? stopped_at : backend_usec()) - stood_still) / 1000) + 1;
}

// Sleeps in pieces, with a look at the buttons in between, and at the sound:
// its notes change 18.2 times a second, and a menu sleeps longer than that.
void Timer_Sleep(int ms)
{
	static int in;

	asked = 0;
	while (ms > 0) {
		int piece = ms > 10 ? 10 : ms;

		backend_sleep(piece * 1000);
		ms -= piece;
		input_poll();
		if (!in && ms > 0) {
			in = 1;
			swsndupdate();
			in = 0;
		}
	}
}

// ---- the picture -----------------------------------------------------------------------

// The game clips what it draws at the sides, and trusts its own numbers for
// the rest: a plane above the top of the picture is drawn above it. Rows
// above and below take that.
#define GUARD 32
#define PITCH SEEN_W

static uint8_t store[(SCR_HGHT + 2 * GUARD) * PITCH];
static const uint8_t nothing[GUARD * PITCH];
static int initted;
unsigned video_strays;

int pager_width = NARROW;

#ifdef PAGER
static int flight;                      // the picture is a flight's
static int flown;                       // and this game has shown one: it waits for nobody

void pager_clear(void)
{
	pager_width = NARROW;
	flight = 0;
}

void pager_flight(void)
{
	pager_width = set.wide ? WIDE : NARROW;
	flight = flown = 1;
}
#else
#define flight (input_get_mode() == MODE_FLIGHT)
#define flown 1
#endif

int video_flown(void) { return flown; }

static const struct { const char *name; uint8_t rgb[4][3]; } palettes[] = {
	{ "CGA 1",      { { 0, 0, 0 }, { 0, 255, 255 }, { 255, 0, 255 }, { 255, 255, 255 } } },
	{ "CGA 2",      { { 0, 0, 0 }, { 0, 255, 0 }, { 255, 0, 0 }, { 255, 255, 0 } } },
	{ "CGA 3",      { { 0, 0, 0 }, { 0, 255, 255 }, { 255, 0, 0 }, { 255, 255, 255 } } },
	{ "Mono Amber", { { 0, 0, 0 }, { 255, 170, 16 }, { 242, 125, 0 }, { 255, 226, 52 } } },
	{ "Mono Green", { { 0, 0, 0 }, { 12, 238, 56 }, { 8, 202, 48 }, { 49, 253, 90 } } },
	{ "Mono Grey",  { { 0, 0, 0 }, { 222, 222, 210 }, { 182, 186, 182 }, { 255, 255, 255 } } },
	{ "Tosh LCD 1", { { 213, 226, 138 }, { 150, 160, 150 }, { 120, 120, 160 }, { 0, 20, 200 } } },
	{ "Tosh LCD 2", { { 0, 20, 200 }, { 120, 120, 160 }, { 150, 160, 150 }, { 213, 226, 138 } } },
	{ "Tosh LCD 3", { { 0x72, 0x88, 0x79 }, { 0x4b, 0x6e, 0x75 }, { 0x42, 0x5a, 0x75 }, { 0x27, 0x46, 0x6d } } },
	{ "IBM LCD",    { { 0x6b, 0x85, 0x88 }, { 0x56, 0x6b, 0x6e }, { 0x42, 0x52, 0x54 }, { 0x2e, 0x39, 0x3b } } },
	{ "Tandy LCD",  { { 0x48, 0xad, 0x68 }, { 0x36, 0x8c, 0x61 }, { 0x24, 0x6c, 0x5a }, { 0x13, 0x4a, 0x54 } } },
	{ "Gas Plasma", { { 0x7d, 0x1b, 0x02 }, { 0xd3, 0x41, 0x00 }, { 0xa8, 0x2e, 0x01 }, { 0xfe, 0x54, 0x00 } } },
	{ "Atari",      { { 0x00, 0x00, 0x00 }, { 0x00, 0x77, 0xff }, { 0xff, 0x00, 0x00 }, { 0xff, 0xff, 0xff } } },
	{ "Muted",      { { 0x00, 0x00, 0x00 }, { 0x78, 0xc3, 0xd6 }, { 0xc5, 0x51, 0xc5 }, { 0xc7, 0xc7, 0xc7 } } },
};
#define PALETTES ((int)(sizeof(palettes) / sizeof(palettes[0])))

static uint16_t pal[4];                 // the four colours, as the panel takes them
static uint16_t grey;                   // between the palette's paper and its ink: the line under the picture

bool vid_fullscreen = false;            // (a setting of upstream's that has no meaning here)

void Vid_SetVideoPalette(int palette)
{
	int i;

	if (palette < 0 || palette >= PALETTES) palette = 0;
	for (i = 0; i < 4; i++) {
		const uint8_t *c = palettes[palette].rgb[i];

		pal[i] = (c[0] & 0xf8) << 8 | (c[1] & 0xfc) << 3 | c[2] >> 3;
	}
	{
		const uint8_t *paper = palettes[palette].rgb[0], *ink = palettes[palette].rgb[3];

		grey = ((paper[0] + ink[0]) / 2 & 0xf8) << 8 | ((paper[1] + ink[1]) / 2 & 0xfc) << 3 | (paper[2] + ink[2]) / 2 >> 3;
	}
	if (initted) Vid_Update();
}

const char *Vid_GetVideoPaletteName(int palette)
{
	return palettes[palette < 0 || palette >= PALETTES ? 0 : palette].name;
}

int Vid_GetNumVideoPalettes(void) { return PALETTES; }

static void leave(void)
{
	backend_sound_exit();
	backend_exit();
}

int video_ready(void) { return initted; }

void Vid_Init(void)
{
	unsigned seed;

	if (initted) return;
	vid_vram = store + GUARD * PITCH;
	vid_pitch = PITCH;
	settings_load();
	backend_init();
	atexit(leave);
	Vid_SetVideoPalette(0);
	// (the game has chosen its random numbers just before this: a test wants its own)
	seed = backend_seed();
	if (seed) {
		explseed = seed;
		srand(seed);
	}
	initted = 1;
}

void Vid_Reset(void)
{
	if (initted) Vid_Update();
}

// ---- the line under the picture ----------------------------------------------------------

#define GREEN  0x2ee5
#define RED    0xf965

// (the font has no dot that fills its square)
static const uint8_t button[8] = { 0x3c, 0x7e, 0xff, 0xff, 0xff, 0xff, 0x7e, 0x3c };

// \1 is a green button, \2 a red one; the rest the game's own letters
static void write_at(panel_image *im, const char *s, int x, int y, uint16_t colour)
{
	int i, j;

	for (; *s; s++, x += 8) {
		const uint8_t *g = *s == 1 || *s == 2 ? button : font_data + 8 * (uint8_t)*s;
		uint16_t c = *s == 1 ? GREEN : *s == 2 ? RED : colour;

		if (x < 0 || x + 8 > SEEN_W) continue;
		for (j = 0; j < 8; j++)
			for (i = 0; i < 8; i++)
				if (g[j] & 0x80 >> i) (*im)[x + i][SEEN_H - 1 - (y + j)] = c;
	}
}

static void write_line(panel_image *im, const char *s, int y)
{
	write_at(im, s, (SEEN_W - 8 * (int)strlen(s)) / 2, y, grey);
}

// The Pager's menu over a flight that goes on (pager_menu.c): a box in the
// middle, with the look of the game's menus.
#define OVER_COLS 28
#define OVER_ROWS 13

static void draw_over(panel_image *im)
{
	int x0 = (SEEN_W - OVER_COLS * 8) / 2, y0 = VIEW_TOP + (SCR_HGHT - OVER_ROWS * 8) / 2;
	int x1 = x0 + OVER_COLS * 8, y1 = y0 + OVER_ROWS * 8, battery = backend_battery();
	int x, y, i, at;
	const char *s;
	char text[24];

	for (x = x0 - 6; x < x1 + 6; x++)
		for (y = y0 - 6; y < y1 + 6; y++) {
			int edge = x == x0 - 5 || x == x1 + 4 || y == y0 - 5 || y == y1 + 4;

			(*im)[x][SEEN_H - 1 - y] = pal[edge ? 3 : 0];
		}
	write_at(im, "PAGER", (SEEN_W - 5 * 8) / 2, y0, pal[2]);
	for (i = 0; (s = menu_over_line(i, &at)) && i + 2 < OVER_ROWS; i++)
		write_at(im, s, x0 + 8, y0 + (i + 2) * 8, pal[at ? 2 : 3]);
	if (battery >= 0) {
		snprintf(text, sizeof(text), "Battery %d%%", battery);
		write_at(im, text, x0 + 8 + 4 * 8, y1 - 8, grey);
	}
}

// Eight columns at a time. A column read top to bottom touches a new cache
// line for every dot; eight neighbours share them.
#define STRIP 8

void Vid_Update(void)
{
	uint8_t *below = store + (GUARD + SCR_HGHT) * PITCH;
	panel_image *im;
	const char *line;
	int width = SCR_WDTH, left = (SEEN_W - width) / 2;
	int x, y, i;

	if (!initted) return;
	if (memcmp(store, nothing, sizeof(nothing)) || memcmp(below, nothing, sizeof(nothing))) {
		video_strays++;
		memset(store, 0, sizeof(nothing));
		memset(below, 0, sizeof(nothing));
	}
	im = backend_frame();
	for (x = 0; x < SEEN_W; x++)
		for (y = 0; y < SEEN_H; y++)
			(*im)[x][y] = pal[0];
	for (x = 0; x < width; x += STRIP) {
		const uint8_t *s = vid_vram + x + (SCR_HGHT - 1) * PITCH;
		uint16_t *d = &(*im)[left + x][SEEN_H - VIEW_TOP - SCR_HGHT];

		for (y = 0; y < SCR_HGHT; y++, s -= PITCH, d++)
			for (i = 0; i < STRIP; i++)
				d[i * PANEL_W] = pal[s[i] & 3];
	}
	if (flight && menu_over()) draw_over(im);
	line = flight && !menu_over() ? "" : input_line();
	if (*line) write_line(im, line, VIEW_TOP + VIEW_H + 2);
	feel(flight);
	backend_present();
	input_poll();
}

// ---- what the game has for a controller and a touch screen ---------------------------------

// The game's menus take a game controller's D-pad and buttons, and show where
// one is in them: the Pager is that controller. In a flight it is the keyboard
// instead: its buttons are keys, which the game's own menu can change, and its
// help at the start names them.
bool Vid_HaveController(void) { return !flight; }
const char *Vid_ControllerButtonName(enum gamekey key) { return Vid_KeyName(keybindings[key]); }
int controller_bindings[NUM_KEYS];      // (kept in the settings file by the game; not used)

// Where the game shows what a touch screen needs, it says what comes next: a
// flight, or a menu's keys. (src/touch_area.c is not built.) A flight over
// the network begins with a wait for the other player.
void Vid_ShowTouchGameControls(void)
{
	input_mode(MODE_FLIGHT);
#ifdef PAGER
	flown = 0;
#endif
}

void Vid_ShowTouchKeys(const char *keys)
{
	(void)keys;
	if (input_get_mode() == MODE_FLIGHT) input_mode(MODE_MENU);
}

void Vid_DrawTouchControls(void) { }
const struct touch_button *Vid_GetTouchButton(int x, int y) { (void)x, (void)y; return NULL; }
void Vid_TouchButtonPress(const struct touch_button *b, bool pressed) { (void)b, (void)pressed; }

#ifdef PAGER
// Where the game names a key for leaving a menu: the line under the picture
// says it for the buttons.
bool pager_buttons(void) { return !input_keyboard(); }

// The last lines of the help at the start of a flight: upstream's are Ctrl-R
// and Ctrl-Q, which are in the menu here.
bool pager_help(int row)
{
	if (input_keyboard()) return false;
	swposcur(1, row);
	swputs("Menu       - Hold Power");
	return true;
}
#endif

// ---- the rest ---------------------------------------------------------------------------

char *Vid_GetPrefPath(void) { return (char *)pager_home; }

// Upstream says it to the terminal and ends. Here it is said on the panel,
// and the game starts again. That the other machine of a game over the
// network is not there any more is said so as well, and is how such a game
// ends for the one who did not leave first.
void ErrorExit(char *s, ...)
{
	static int in;
	char text[200], *p = text;
	va_list args;
	int row = 9, i, gone;

	va_start(args, s);
	vsnprintf(text, sizeof(text), s, args);
	va_end(args);
	fprintf(stderr, "sopwith: %s\n", text);
	if (!initted || in++ || !backend_restarts()) exit(1);
	if (input_gave_up()) pager_again();     // (who gave up knows why it ended)
	gone = !strncmp(text, "commin:", 7) || !strncmp(text, "commout:", 8);
	// (and so does who has won or lost: the other program was the first to end)
	if (gone && playmode == PLAYMODE_ASYNCH && flown && consoleplayer && consoleplayer->ob_endsts) pager_again();

	Vid_ClearBuf();
	swcolor(2);
	swposcur(2, 6);
	swputs(gone ? "The other player is gone:" : "The game has ended:");
	swcolor(3);
	while (*p && row < 20) {                // 36 letters to a line, broken at a space
		int n = strlen(p);

		if (n > 36) for (n = 36; n > 12 && p[n] != ' '; n--) { }
		swposcur(2, row++);
		for (i = 0; i < n; i++) swputc(p[i]);
		p += n;
		while (*p == ' ') p++;
	}
	input_mode(MODE_MENU);
	input_say("Press a button");
	Vid_Update();
	input_any();
	for (i = 0; i < 600 && !(i > 30 && input_any()); i++) {
		backend_sleep(10000);
		input_poll();
	}
	pager_again();
	exit(1);
}
