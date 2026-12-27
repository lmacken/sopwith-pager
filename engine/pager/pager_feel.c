// pager_feel.c - lights and motor, from what happens in the game
//
// Nothing in the game is changed for this: once for every picture the player's
// plane is looked at.
//
//   the motor          short when the plane is hit, long when it crashes
//   Green's lamp       there are rounds left for the gun
//   Red's lamp         there are bombs left
//   the D-pad's lamps  red: hit, falling or crashed; amber: stalled, or little
//                      fuel left (it blinks); blue: the plane flies itself
//                      home; green: it is at home, being mended and loaded
//
// In a menu the lamps of Green and Red are on: those are its buttons.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <stdio.h>

#include "sw.h"
#include "swmain.h"
#include "pager.h"

#define C_RED   0x100
#define C_AMBER 0x110
#define C_GREEN 0x010
#define C_BLUE  0x001

static int is_down(obstate_t s) { return s == HIT || s == FALLING || s == CRASHED; }

void feel(int flight)
{
	static int was_flight, was_state, was_wounded, pictures;
	uint16_t pad[4] = { 0, 0, 0, 0 };
	OBJECTS *p = consoleplayer;
	int colour = 0, i;

	pictures++;
	if (!flight || !p) {
		was_flight = 0;
		backend_lights(pad, set.lights, set.lights);
		return;
	}
	if (was_flight && set.vibrate) {
		int wounded = p->ob_state == WOUNDED || p->ob_state == WOUNDSTALL;

		if (p->ob_state == CRASHED && was_state != CRASHED) backend_vibrate(300);
		else if (is_down(p->ob_state) && !is_down(was_state)) backend_vibrate(120);
		else if (wounded && !was_wounded) backend_vibrate(60);
		was_wounded = wounded;
	}
	was_state = p->ob_state;
	was_flight = 1;

	if (is_down(p->ob_state) || p->ob_state == WOUNDED || p->ob_state == WOUNDSTALL) colour = C_RED;
	else if (p->ob_state == STALLED) colour = C_AMBER;
	else if (p->ob_athome) colour = C_GREEN;
	else if (p->ob_home) colour = C_BLUE;
	else if (p->ob_life < MAXFUEL / 8 && pictures / 4 % 2) colour = C_AMBER;
	for (i = 0; i < 4; i++) pad[i] = colour;
	if (!set.lights) {
		backend_lights((const uint16_t[4]){ 0, 0, 0, 0 }, 0, 0);
		return;
	}
	backend_lights(pad, p->ob_rounds > 0, p->ob_bombs > 0);
}

// ---- for logs and tests -----------------------------------------------------------------

// Where the game is. The number at the end is made of every object that there
// is: two games that went the same way have the same one.
const char *pager_state(void)
{
	static const char *const modes[] = { "flight", "menu", "text" };
	const char *mode = menu_over() ? "over" : modes[input_get_mode()];
	static char s[256];
	OBJECTS *o, *p = consoleplayer;
	unsigned h = 2166136261u;
	int n = 0;

#define MIX(v) (h = (h ^ (unsigned)(v)) * 16777619u)
	for (o = objtop; o; o = o->ob_next, n++) {
		MIX(o->ob_type); MIX(o->ob_state); MIX(o->ob_x); MIX(o->ob_y); MIX(o->ob_dx); MIX(o->ob_dy);
		MIX(o->ob_angle); MIX(o->ob_orient); MIX(o->ob_speed); MIX(o->ob_accel); MIX(o->ob_life);
		MIX(o->ob_hitcount); MIX(o->ob_rounds); MIX(o->ob_bombs); MIX(o->ob_faction);
		MIX(o->ob_score.score); MIX(o->ob_crashcnt);
	}
	MIX(explseed);
#undef MIX
	if (!p)
		snprintf(s, sizeof(s), "%s play=%d", mode, playmode);
	else
		snprintf(s, sizeof(s), "%s play=%d level=%d move=%d x=%d y=%d state=%d angle=%d flip=%d speed=%d "
			"fuel=%d rounds=%d bombs=%d crashes=%d score=%d home=%d homing=%d end=%d objects=%d game=%08x strays=%u",
			mode, playmode, gamenum, countmove, p->ob_x, p->ob_y, p->ob_state,
			p->ob_angle, p->ob_orient, p->ob_speed, p->ob_life, p->ob_rounds, p->ob_bombs,
			p->ob_crashcnt, p->ob_score.score, p->ob_athome, p->ob_home, p->ob_endsts, n, h, video_strays);
	return s;
}
