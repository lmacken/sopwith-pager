// pager_pilot.c - a pilot for the tests: it plays the game with the Pager's buttons
//
// It sees what a player sees, the game's objects and its ground, and all it
// does is press the seven buttons, through the same door as a finger. It is
// there to show that the game can be won with them, and to fly for the films
// in the README. It is not in the Pager's program.
//
//   takes off, climbs, and keeps above the ground and what stands on it
//   bombs what it flies over: it drops a bomb when the game's own rules say
//     that it will land on a target of the enemy's
//   shoots what stands too high to be flown over, and what flies into its sights
//   opens the Pager's menu and takes "fly home" when fuel or bombs run low,
//     waits to be mended and loaded, and takes off again
//
// It counts in whole numbers only: on the Pager's processor under an emulator
// it flies the same flight as on any other machine.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <stdio.h>
#include <stdlib.h>

#include "sw.h"
#include "swinit.h"
#include "swmain.h"
#include "swobject.h"
#include "video.h"
#include "pager.h"

#define LOOK        7       // turns that it thinks ahead
#define CLEAR       12      // what it keeps under its wheels
#define OVER        60      // how far over a target it bombs from: what it blows up flies high
#define LOOP        146     // but no higher than this: over it there is sky for half a loop
#define PAST        300     // how far past a target it flies before it comes back
#define WALL        170     // ground this high is not flown over
#define CEILING     197     // and the sky ends here
#define HIGH        194     // as high as it flies, to shoot what stands on a ledge

static int levels = -1;                 // --pilot N: leave when N levels are won (0: never), -1: no pilot
static int level_was = -1;
static int turn;                        // of its own count
static int dir = 1;                     // 1: to the right
static OBJECTS *goal;
static int away;                        // it leaves the wall that its goal stands on
static int phase;                       // 0: flies; 1: wants the menu; 2: is flown home
static int power_at, menu_turns, home_turns, flip_at = -9, aloft, said_lost;
static int bomb_until, bomb_back;       // a bomb of its own is in the air; the way it turns back, over the top

static struct { OBJECTS *ob; int until; } bombed[8];    // a bomb is on its way to these

// PILOT_LOG=1 in the environment: where the plane is and what the pilot does,
// turn by turn, on stderr, and what was near it when it went down. 2: and
// what flies near it all the time. That is how to find out what it died of.
static int logging, down_was;
static int log_h, log_by, log_good;

static void log_near(const OBJECTS *p, int reach, int all)
{
	OBJECTS *o;

	for (o = objtop; o; o = o->ob_next)
		if (o != p && (all || (o->ob_type != TARGET && o->ob_type != SMOKE))
		 && abs(o->ob_x - p->ob_x) < reach && abs(o->ob_y - p->ob_y) < reach)
			fprintf(stderr, " type%d(%d,%d;%d,%d)", o->ob_type, o->ob_x - p->ob_x, o->ob_y - p->ob_y, o->ob_dx, o->ob_dy);
	fprintf(stderr, "\n");
}

// ---- the buttons ---------------------------------------------------------------------------

static int held[8], nheld, want[8], nwant;

static void press(int code)
{
	int i;

	for (i = 0; i < nwant; i++)
		if (want[i] == code) return;
	if (code && nwant < 8) want[nwant++] = code;
}

static void key(enum gamekey k) { press(keybindings[k]); }

// let go of what is not wanted any more, and press what is
static void fingers(void)
{
	int i, j;

	for (i = 0; i < nheld; i++) {
		for (j = 0; j < nwant && want[j] != held[i]; j++) { }
		if (j < nwant) continue;
		pager_event(0, held[i], 0);
		held[i--] = held[--nheld];
	}
	for (j = 0; j < nwant; j++) {
		for (i = 0; i < nheld && held[i] != want[j]; i++) { }
		if (i < nheld) continue;
		held[nheld++] = want[j];
		pager_event(0, want[j], 1);
	}
	nwant = 0;
}

// ---- what it sees --------------------------------------------------------------------------

static int *top, top_n;                 // the ground, and what stands on it, for every column

static void survey(void)
{
	int n = currgame->gm_max_x, x;
	OBJECTS *o;

	if (n > top_n) {
		top = realloc(top, n * sizeof(*top));
		top_n = n;
	}
	for (x = 0; x < n; x++) top[x] = ground[x];
	for (o = objtop; o; o = o->ob_next)
		if ((o->ob_type == TARGET || o->ob_type == OX) && o->ob_state == STANDING)
			for (x = o->ob_x - 3; x < o->ob_x + o->ob_symbol->w + 3; x++)
				if (x >= 0 && x < n && top[x] < o->ob_y + 1) top[x] = o->ob_y + 1;
}

static int highest(int x0, int x1)
{
	int n = currgame->gm_max_x, h = 0, x;

	if (x0 > x1) { x = x0; x0 = x1; x1 = x; }
	if (x0 < 0) x0 = 0;
	if (x1 >= n) x1 = n - 1;
	for (x = x0; x <= x1; x++)
		if (top[x] > h) h = top[x];
	return h;
}

static int enemy(const OBJECTS *o, const OBJECTS *p)
{
	return o->ob_faction != p->ob_faction
	    && ((o->ob_type == TARGET && o->ob_state == STANDING) || (o->ob_type == BALLOON && o->ob_state == FLYING));
}

// too high to be flown over: it is shot from the side
static int ledge(const OBJECTS *o) { return o->ob_y + OVER + 8 > HIGH; }

static int is_bombed(const OBJECTS *o)
{
	int i;

	for (i = 0; i < 8; i++)
		if (bombed[i].ob == o && bombed[i].until > turn) return 1;
	return 0;
}

static int middle(const OBJECTS *o) { return o->ob_x + o->ob_symbol->w / 2; }

// ---- thinking ahead --------------------------------------------------------------------------

// Where the plane is after "turns" turns, if it turns by "first" now and then
// by "by" a turn until it points to "heading": the least room it has under it
// on the way, or -1 if it leaves the sky.
static int path(const OBJECTS *p, int first, int by, int heading, int turns)
{
	int x = p->ob_x << 8, y = p->ob_y << 8, a = p->ob_angle, s = p->ob_speed, least = 999, i;

	if (s < gminspeed) s = gminspeed;
	for (i = 0; i < turns; i++) {
		int room;

		if (!i) a = (a + first) & 15;
		else if (a != heading) a = (a + by) & 15;
		x += s * COS(a);
		y += s * SIN(a);
		if (y >> 8 > CEILING) return -1;
		room = (y >> 8) - 15 - highest(x >> 8, (x >> 8) + 15);
		if (room < least) least = room;
	}
	return least;
}

// the shorter way round from one heading to another: 1 is anticlockwise
static int round_to(int from, int to)
{
	int d = (to - from) & 15;

	return !d ? 0 : d <= 8 ? 1 : -1;
}

// level flight the way the plane points (or is to go, if it points up or down)
static int level(int a) { return COS(a) > 0 ? 0 : COS(a) < 0 ? 8 : dir > 0 ? 0 : 8; }

// A turn is good if the plane can still get away after it, by levelling out
// or by climbing.
static int good(const OBJECTS *p, int first)
{
	int a = (p->ob_angle + first) & 15, flat = level(a), up = (flat + (flat ? -2 : 2)) & 15;
	int one = path(p, first, round_to(a, flat), flat, LOOK), two = path(p, first, round_to(a, up), up, LOOK);

	return one > two ? one : two;
}

// A bomb let go now, by the game's own rules (initbomb, movebomb, adjustfall):
// the target of the enemy's that it lands on, if it does.
static OBJECTS *bomb(const OBJECTS *p, int *turns)
{
	int a = (p->ob_angle + (p->ob_orient ? ANGLES / 4 : 3 * ANGLES / 4)) % ANGLES;
	int x = p->ob_x + ((COS(a) * 10) >> 8) + 4, y = p->ob_y + ((SIN(a) * 10) >> 8) - 4;
	int dx = p->ob_dx, dy = p->ob_dy, life = BOMBLIFE, n, i;
	OBJECTS *o;

	for (n = 1; n < 90; n++) {
		if (--life <= 0) {
			if (dy < 0) dx += dx < 0 ? 1 : dx > 0 ? -1 : 0;
			if (dy > -10) dy--;
			life = BOMBLIFE;
		}
		x += dx;
		y += dy;
		if (x < 0) x = 0;
		if (x > (int)currgame->gm_max_x - 10) x = currgame->gm_max_x - 10;
		if (y < 8 || y >= MAX_Y) return NULL;
		for (o = objtop; o; o = o->ob_next) {
			if (o->ob_type != TARGET || o->ob_state != STANDING) continue;
			if (x >= o->ob_x + o->ob_symbol->w || x + 8 <= o->ob_x) continue;
			if (y - 7 > o->ob_y || y < o->ob_y - o->ob_symbol->h + 1) continue;
			// (its own, or only a corner of one: not this bomb)
			if (!enemy(o, p) || x + 4 < o->ob_x + 2 || x + 4 > o->ob_x + o->ob_symbol->w - 2) return NULL;
			*turns = n;
			return o;
		}
		for (i = 1; i < 7; i++)
			if (y - 7 <= ground[x + i]) return NULL;
	}
	return NULL;
}

// One of the enemy's planes is where the bullets go.
static int in_sights(const OBJECTS *p)
{
	int a = p->ob_angle, c = COS(a), s = SIN(a);
	OBJECTS *o;

	if (!c) return 0;
	for (o = objtop; o; o = o->ob_next) {
		int far, off;

		if (o == p) continue;
		if (o->ob_type == PLANE) {
			if (o->ob_faction == p->ob_faction || o->ob_state >= FINISHED || o->ob_state == CRASHED) continue;
		} else if (o->ob_type != BALLOON) continue;
		far = (o->ob_x + o->ob_symbol->w / 2 - (p->ob_x + 8)) * (c > 0 ? 1 : -1);
		if (far < 14 || far > 150) continue;
		off = (o->ob_y - o->ob_symbol->h / 2) - (p->ob_y - 8 + far * s / abs(c));
		if (abs(off) <= 7) return 1;
	}
	return 0;
}

// Something comes its way: birds, what an explosion throws up, the enemy's
// planes. Over it or under it, and for a while.
static int dodge_h, dodge_until;

static int in_the_way(const OBJECTS *p, int h)
{
	int soon = 99, t;
	OBJECTS *o;

	for (o = objtop; o; o = o->ob_next) {
		if (o == p) continue;
		if (o->ob_type == PLANE) {
			if (o->ob_state >= FINISHED || o->ob_state == CRASHED || o->ob_athome) continue;
		} else if (o->ob_type != FLOCK && o->ob_type != BIRD && o->ob_type != EXPLOSION) continue;
		for (t = 1; t < 14 && t < soon; t++) {
			int x = o->ob_x + o->ob_symbol->w / 2 + t * o->ob_dx - (p->ob_x + 8 + t * p->ob_dx);
			int y = o->ob_y - o->ob_symbol->h / 2 + t * o->ob_dy - (p->ob_y - 8 + t * p->ob_dy);

			if (abs(x) > 14 + o->ob_symbol->w / 2 || abs(y) > 22) continue;
			soon = t;
			// (under it, if it is over the plane, or if there is no sky left)
			dodge_h = y > 0 || p->ob_y + 44 > HIGH - 6 ? p->ob_y - 44 : p->ob_y + 44;
			dodge_until = turn + 8;
		}
	}
	return turn < dodge_until ? dodge_h : h;
}

// ---- flying ----------------------------------------------------------------------------------

// (Power, let go of a turn ago, turns the plane over together with what is
// pressed now)
static int upside(const OBJECTS *p) { return (p->ob_orient != 0) != (flip_at == turn - 1); }

static void turn_by(const OBJECTS *p, int by)
{
	int up = (by > 0) != upside(p);

	if (!by) return;
	if (conf_harrykeys && upside(p)) up = !up;
	key(up ? KEY_PULLUP : KEY_PULLDOWN);
}

// to height h, the way "dir" says; "tight": to the dot
static void steer(const OBJECTS *p, int h, int tight)
{
	int a = p->ob_angle, flat = dir > 0 ? 0 : 8, up = dir > 0 ? 1 : -1;
	int nose = dir > 0 ? p->ob_x + 16 : p->ob_x, least, e, to, by, best, r;

	if (p->ob_accel < MAX_THROTTLE) key(KEY_ACCEL);

	// right side up
	if (COS(a) && (COS(a) < 0) != upside(p) && turn - flip_at > 3 && phase != 1) {
		key(KEY_FLIP);
		flip_at = turn;
	}

	least = highest(p->ob_x - 6, p->ob_x + 22);
	r = highest(nose, nose + dir * 90);
	if (r > least) least = r;
	least += 15 + CLEAR;
	if (h < least) h = least;
	if (h > HIGH) h = HIGH;
	if (!tight && h > HIGH - 6) h = HIGH - 6;

	e = h - p->ob_y;
	to = e > 24 ? flat + 2 * up : e > (tight ? 2 : 6) ? flat + up
	   : e >= (tight ? -2 : -6) ? flat : e >= -30 ? flat - up : flat - 2 * up;
	to &= 15;

	if (level(a) != flat) {
		// The other way: over the top if there is sky for it, or else
		// under, or else not yet.
		int top_by = COS(a) > 0 ? 1 : -1;
		int over = path(p, top_by, top_by, flat, 12), under = path(p, -top_by, -top_by, flat, 12);

		if (over >= 3) by = top_by;
		else if (under >= 3 && turn >= bomb_until) by = -top_by;        // (a bomb of its own is down there)
		else {
			// neither: straight on, to where there is room
			flat = level(a);
			up = flat ? -1 : 1;
			e = 120 - p->ob_y;
			to = (e > 10 ? flat + up : e < -10 ? flat - up : flat) & 15;
			by = round_to(a, to);
		}
	} else
		by = round_to(a, to);

	// (near the ground it climbs, whatever else it wants)
	if (p->ob_y - 15 - highest(p->ob_x, p->ob_x + 15) < 6 && aloft < 12) {
		turn_by(p, round_to(a, (level(a) + (level(a) ? -2 : 2)) & 15));
		return;
	}
	best = good(p, by);
	if (best < 2)
		for (r = -1; r <= 1; r++) {
			int g = good(p, r);

			if (g > best) { best = g; by = r; }
		}
	log_h = h, log_by = by, log_good = best;
	turn_by(p, by);
}

static OBJECTS *nearest(const OBJECTS *p)
{
	OBJECTS *o, *best = NULL;

	for (o = objtop; o; o = o->ob_next)
		if (enemy(o, p) && !is_bombed(o)
		 && (!best || abs(middle(o) - p->ob_x - 8) < abs(middle(best) - p->ob_x - 8))) best = o;
	return best;
}

static void fly(const OBJECTS *p)
{
	int a = p->ob_angle, now = COS(a) > 0 ? 1 : COS(a) < 0 ? -1 : dir;     // the way it flies
	int nose = dir > 0 ? p->ob_x + 16 : p->ob_x, h = 120, tight = 0, n, i;
	int wall = highest(nose + dir * 60, nose + dir * 150) >= WALL || nose + dir * 150 < 0
	        || nose + dir * 150 >= (int)currgame->gm_max_x;
	OBJECTS *o;

	if (!goal || !enemy(goal, p) || is_bombed(goal)) {
		goal = nearest(p);
		away = 0;
	}

	if (goal && ledge(goal)) {
		// It stands on the wall at the end of the world: at it, level with
		// it, shooting, and away in time.
		int to = middle(goal) > p->ob_x + 8 ? 1 : -1;
		int far = to > 0 ? goal->ob_x - (p->ob_x + 16) : p->ob_x - (goal->ob_x + goal->ob_symbol->w);

		if (away && far > 300) away = 0;
		if (!away && far < 90) away = 1;
		dir = away ? -to : to;
		if (!away && far < 320) {
			// (not before: birds live up there)
			h = goal->ob_y - 2 > HIGH ? HIGH : goal->ob_y - 2;
			tight = 1;
			if (far < 175 && a == (to > 0 ? 0 : 8) && abs(p->ob_y - h) <= 4) key(KEY_FIRE);
		}
	} else {
		if (goal) {
			int past = (p->ob_x + 8 - middle(goal)) * dir;

			if (past >= PAST || (past > 0 && wall)) dir = -dir;
			h = goal->ob_y + OVER > LOOP ? LOOP : goal->ob_y + OVER;
		}
		if (wall && highest(nose + dir * 60, nose + dir * 150) >= WALL) dir = -dir;
	}

	// A bomb, if one would land well, and not on the plane: a bomb goes on
	// the way the plane went. So the plane is right side up for it and does
	// not climb; and it knows how it gets away: straight on and no lower
	// until the bomb is down, or back over the top, if a wall is ahead.
	if (turn >= bomb_until && !p->ob_bdelay && (p->ob_bombs || playmode == PLAYMODE_NOVICE) && turn - flip_at > 2
	 && COS(a) && (COS(a) < 0) == (p->ob_orient != 0) && p->ob_dy <= 0
	 && (o = bomb(p, &n)) && !is_bombed(o)) {
		int on = path(p, 0, 0, a, n + 14) >= 3;
		int back = path(p, now, now, now > 0 ? 8 : 0, 12) >= 3;

		if (on || back) {
			key(KEY_BOMB);
			for (i = 0; i < 7 && bombed[i].until > turn; i++) { }
			bombed[i].ob = o;
			bombed[i].until = turn + n + 4;
			bomb_until = turn + n + 2;
			bomb_back = on ? 0 : -now;
		}
	}
	if (in_sights(p) && (p->ob_rounds || playmode == PLAYMODE_NOVICE)) key(KEY_FIRE);
	n = in_the_way(p, h);
	if (n != h) {
		h = n;
		tight = 0;
	}
	if (turn < bomb_until && bomb_back) {
		dir = bomb_back;
		steer(p, h < p->ob_y ? p->ob_y : h, 0);
	} else if (turn < bomb_until) {
		int d = dir;

		dir = now;
		steer(p, h < p->ob_y ? p->ob_y : h, tight);
		dir = d;
	} else
		steer(p, h, tight);
}

// ---- a turn ----------------------------------------------------------------------------------

void pilot_start(int n)
{
	levels = n;
	logging = getenv("PILOT_LOG") ? atoi(getenv("PILOT_LOG")) : 0;
}

void pilot_picture(int frame)
{
	OBJECTS *p = consoleplayer;
	int home, low;

	if (levels < 0) return;
	if (menu_open || menu_over()) {
		// the Pager's menu: its first line is "fly home"
		if (phase == 1 && ++menu_turns % 8 == 3) press(LK_GREEN);
		fingers();
		return;
	}
	if (phase == 1 && menu_turns) {
		phase = 2;
		home_turns = 0;
		printf("pilot: home by the menu at %d, fuel=%d bombs=%d\n", frame, p ? p->ob_life : 0, p ? p->ob_bombs : 0);
	}
	menu_turns = 0;
	if (input_get_mode() != MODE_FLIGHT || !p || !video_flown()) {
		fingers();
		return;
	}
	turn++;
	if (level_was < 0) level_was = gamenum;
	if (gamenum != level_was) {
		printf("pilot: level %d won at %d, crashes=%d score=%d\n", level_was + 1, frame, p->ob_crashcnt, p->ob_score.score);
		level_was = gamenum;
		goal = NULL;
		if (levels && !--levels) exit(0);
	}
	if (p->ob_endsts == LOSER && !said_lost++) printf("pilot: lost at %d\n", frame);
	if (p->ob_endsts != PLAYING || p->ob_state == CRASHED || p->ob_state == FALLING || p->ob_state >= FINISHED) {
		if (logging && !down_was) {
			fprintf(stderr, "pilot %d: down (state %d) at x=%d y=%d, ground %d; near it:",
			        frame, p->ob_state, p->ob_x, p->ob_y, ground[p->ob_x + 8]);
			log_near(p, 48, 1);
		}
		down_was = 1;
		phase = 0;
		fingers();
		return;
	}
	down_was = 0;

	if (logging)
		fprintf(stderr, "pilot %d: . x=%d y=%d a=%d o=%d s=%d acc=%d st=%d home=%d athome=%d phase=%d aloft=%d fuel=%d bombs=%d\n",
		        frame, p->ob_x, p->ob_y, p->ob_angle, p->ob_orient, p->ob_speed, p->ob_accel, p->ob_state, p->ob_home,
		        p->ob_athome, phase, aloft, p->ob_life, p->ob_bombs);
	if (logging > 1) {
		fprintf(stderr, "pilot %d: near", frame);
		log_near(p, 90, 0);
	}
	if (p->ob_athome) {
		// on the ground: mended and loaded first, then off
		if (phase == 2) printf("pilot: landed at %d\n", frame);
		phase = aloft = 0;
		if (p->ob_life >= MAXFUEL
		 && (playmode == PLAYMODE_NOVICE || (p->ob_bombs >= MAXBOMBS && p->ob_rounds >= MAXROUNDS)))
			key(KEY_ACCEL);
		dir = p->ob_orient ? -1 : 1;
		fingers();
		return;
	}
	aloft++;
	if (phase == 2) {
		// the game flies it home, as long as nothing is touched
		if (!p->ob_home && ++home_turns > 3) phase = 0;
		fingers();
		return;
	}

	survey();
	if (PlaneIsStalled(p->ob_state)) {
		// nose down, until it flies again
		key(KEY_ACCEL);
		turn_by(p, round_to(p->ob_angle, 3 * ANGLES / 4));
		fingers();
		return;
	}
	if (aloft < 3) {
		key(KEY_ACCEL);                 // (along the runway)
		fingers();
		return;
	}

	home = abs(p->ob_x - p->ob_original_ob->x);
	low = p->ob_life < home * 3 / 2 + 900;
	if (playmode != PLAYMODE_NOVICE && goal && !ledge(goal) && !p->ob_bombs) low = 1;
	if (playmode != PLAYMODE_NOVICE && goal && ledge(goal) && p->ob_rounds < 12) low = 1;
	if (!phase && low && aloft > 12) {
		phase = 1;
		power_at = 0;
	}
	if (phase == 1) {
		// Power, held, is the menu. Level first, and right side up: Power
		// is what turns the plane over, too.
		int flat = dir > 0 ? 0 : 8;

		phase = 0;
		steer(p, p->ob_y > 150 ? 140 : p->ob_y < 100 ? 110 : p->ob_y, 0);
		phase = 1;
		if (!power_at && p->ob_angle == flat && (p->ob_orient != 0) == (flat == 8) && turn - flip_at > 2) power_at = turn;
		if (power_at) press(LK_POWER);
		fingers();
		return;
	}
	fly(p);
	if (logging) {
		int i;

		fprintf(stderr, "pilot %d: x=%d y=%d a=%d o=%d s=%d dir=%d goal=%d,%d away=%d h=%d by=%d good=%d room=%d keys:",
		        frame, p->ob_x, p->ob_y, p->ob_angle, p->ob_orient, p->ob_speed, dir, goal ? goal->ob_x : -1,
		        goal ? goal->ob_y : -1, away, log_h, log_by, log_good, p->ob_y - 15 - highest(p->ob_x, p->ob_x + 15));
		for (i = 0; i < nwant; i++) fprintf(stderr, " %s", Vid_KeyName(want[i]));
		fprintf(stderr, "\n");
	}
	fingers();
}
