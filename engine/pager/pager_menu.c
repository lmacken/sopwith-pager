// pager_menu.c - the menu that Power opens, and the Pager's own settings
//
// It is one of the game's own menus (src/swmenu.c), and looks and works like
// them. While it is open the game stands still. In a game over the network
// it cannot: there the menu lies over the flight, which goes on.
//
//   fly home           upstream's H: the plane flies itself back, to be mended
//                      and loaded
//   restart            upstream's Ctrl-R: the game from its beginning (not in a
//                      game over the network, where upstream has none)
//   end the game       upstream's Ctrl-Q: to the title, by the high scores. In a
//                      game over the network, upstream's Ctrl-C: the plane goes
//                      down, and the game is over for both
//   Sound              off, or one of three volumes
//   Vibration          the motor, when the plane is hit and when it crashes
//   Lights             the lamps by the buttons
//   Wide view          a flight uses the whole panel, 480 wide, or is 320 as on a PC
//   quit to the Pager
//
// The settings are kept in pager.cfg, beside the game's own sopwith.cfg.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sw.h"
#include "swinit.h"
#include "swmain.h"
#include "swmenu.h"
#include "video.h"
#include "pager.h"

struct settings set = { .volume = 2, .vibrate = 1, .lights = 1, .wide = 1 };
int menu_open;

extern bool isNetworkGame(void);        // src/tcpcomm.c

// ---- the file ----------------------------------------------------------------------------

static const struct { const char *name; int *value, most; } numbers[] = {
	{ "volume", &set.volume, 3 }, { "vibrate", &set.vibrate, 1 },
	{ "lights", &set.lights, 1 }, { "wide", &set.wide, 1 },
};
#define NUMBERS ((int)(sizeof(numbers) / sizeof(numbers[0])))

static const char *path(void)
{
	static char p[320];

	snprintf(p, sizeof(p), "%spager.cfg", pager_home);
	return p;
}

void settings_load(void)
{
	char line[128], name[32], value[48];
	FILE *f = fopen(path(), "r");
	int i;

	if (!f) return;
	while (fgets(line, sizeof(line), f)) {
		if (sscanf(line, "%31s %47s", name, value) != 2) continue;
		for (i = 0; i < NUMBERS; i++)
			if (!strcmp(name, numbers[i].name)) {
				int v = atoi(value);

				*numbers[i].value = v < 0 ? 0 : v > numbers[i].most ? numbers[i].most : v;
			}
		if (!strcmp(name, "host")) snprintf(set.host, sizeof(set.host), "%s", value);
	}
	fclose(f);
}

void settings_save(void)
{
	FILE *f = fopen(path(), "w");
	int i;

	if (!f) return;
	fprintf(f, "# SDL Sopwith on the Pager: what is not the game's own (sopwith.cfg)\n");
	for (i = 0; i < NUMBERS; i++) fprintf(f, "%s %d\n", numbers[i].name, *numbers[i].value);
	if (set.host[0]) fprintf(f, "host %s\n", set.host);
	fclose(f);
}

// ---- the menu ------------------------------------------------------------------------------

static char labels[NUMBERS][32];
static struct menuitem items[12];
static int chosen;

// As the game's own settings are shown: the value in a column of its own.
static void label(void)
{
	static const char *const what[] = { "Sound:", "Vibration:", "Lights:", "Wide view:" };
	static const char *const volume[] = { "off", "1", "2", "3" };
	int i;

	for (i = 0; i < NUMBERS; i++)
		snprintf(labels[i], sizeof(labels[i]), "%-19s%s", what[i],
		         i ? *numbers[i].value ? "on" : "off" : volume[set.volume]);
}

static enum menu_action change(const struct menuitem *item)
{
	int i = (int)(item - items);

	for (i = 0; i < NUMBERS; i++)
		if (item->user_data == numbers[i].value)
			*numbers[i].value = (*numbers[i].value + 1) % (numbers[i].most + 1);
	if (item->user_data == &set.vibrate && set.vibrate) backend_vibrate(60);
	label();
	settings_save();
	return MENU_ACTION_NONE;
}

static enum menu_action choose(const struct menuitem *item)
{
	chosen = item->key;
	return MENU_ACTION_RETURN;
}

static void build(int flight)
{
	static const char keys[] = "SVLW";
	int n = 0, i;

	if (flight) {
		items[n++] = (struct menuitem){ 'H', "fly home", choose, NULL };
		if (!isNetworkGame()) items[n++] = (struct menuitem){ 'R', "restart", choose, NULL };
		items[n++] = (struct menuitem){ 'E', "end the game", choose, NULL };
		items[n++] = (struct menuitem){ 0, "", NULL, NULL };
	}
	label();
	for (i = 0; i < NUMBERS; i++)
		items[n++] = (struct menuitem){ keys[i], labels[i], change, numbers[i].value };
	items[n++] = (struct menuitem){ 0, "", NULL, NULL };
	items[n++] = (struct menuitem){ 'Q', "quit to the Pager", choose, NULL };
	items[n] = (struct menuitem){ 0, NULL, NULL, NULL };
}

static void act(int what)
{
	switch (what) {
	case 'H':
		keysdown[KEY_HOME] |= KEYDOWN_WAS_PRESSED;
		break;
	case 'R':
		gamenum = starting_level;
		swinitlevel();
		break;
	case 'E':
		// (over the network a game ends as upstream's does on Ctrl-C: the
		// plane goes down, for both to see)
		if (isNetworkGame()) input_leave();
		else swrestart();
		break;
	case 'Q':
		exit(0);
	}
}

// ---- over a flight ---------------------------------------------------------------------------

// A game over the network cannot stand still for one of the two: the other's
// game would wait with it, and upstream's way of keeping the two in step
// leaves that player's keys late for a long time afterwards. So there the
// menu lies over the flight, and the flight goes on.
static int over, over_at;               // it is open; the line that is chosen

int menu_over(void) { return over; }
void menu_over_close(void) { over = 0; }

// (what pager_video.c draws: line i, or NULL after the last)
const char *menu_over_line(int i, int *at)
{
	static char line[40];

	if (!items[i].label) return NULL;
	*at = i == over_at;
	if (!items[i].label[0]) return "";
	snprintf(line, sizeof(line), "%c %c - %s", i == over_at ? '\x1a' : ' ', items[i].key, items[i].label);
	return line;
}

static void take(const struct menuitem *item)
{
	if (item->callback == change) change(item);
	else {
		over = 0;
		act(item->key);
	}
}

void menu_over_press(int button)
{
	int i;

	switch (button) {
	case PB_UP:
		for (i = over_at - 1; i >= 0 && !items[i].callback; i--) { }
		if (i >= 0) over_at = i;
		break;
	case PB_DOWN:
		for (i = over_at + 1; items[i].label && !items[i].callback; i++) { }
		if (items[i].label) over_at = i;
		break;
	case PB_GREEN:
		take(&items[over_at]);
		break;
	case PB_RED:
		over = 0;
		break;
	}
}

// a keyboard's: the letter of a line, Return, Escape
void menu_over_key(int ch)
{
	int i;

	if (ch == '\n') menu_over_press(PB_GREEN);
	else if (ch == 27) menu_over_press(PB_RED);
	else
		for (i = 0; items[i].label; i++)
			if (items[i].key && items[i].key == ch) {
				over_at = i;
				take(&items[i]);
				return;
			}
}

// ---- Power, held -----------------------------------------------------------------------------

void pager_menu(void)
{
	static const struct menu menu = { FullscreenBackground, "PAGER", items };
	int flight = input_get_mode() == MODE_FLIGHT;

	if (menu_open || over) return;
	build(flight);
	if (flight && isNetworkGame()) {
		over = 1;
		over_at = 0;
		input_forget();
		return;
	}
	menu_open = 1;
	video_pause(1);
	sound_pause(1);

	chosen = 0;
	RunMenu(&menu);

	menu_open = 0;
	input_forget();
	if (flight) input_mode(MODE_FLIGHT);
	sound_pause(0);
	video_pause(0);
	if (flight || chosen == 'Q') act(chosen);
}
