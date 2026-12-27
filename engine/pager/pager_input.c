// pager_input.c - seven buttons for a game that wants a keyboard
//
//   In a flight the buttons are the game's keys, which its own menu can change
//   (game options, key bindings). As they come:
//   D-pad down     pull up            (a stick, pulled back, as upstream has a gamepad)
//   D-pad up       pull down
//   D-pad right    accelerate
//   D-pad left     decelerate
//   Green          fire the gun
//   Red            drop a bomb
//   Power, tapped  flip the plane
//   Power, held    the Pager's menu, and the game stands still: fly home,
//                  restart, end the game, sound, vibration, lights, the view
//                  (over the network the game goes on, with the menu over it)
//
//   In a menu the D-pad chooses, Green takes, Red goes back: the game's menus
//   take a game controller, and the Pager is one. Power, held, is the Pager's
//   menu there as well.
//
//   A name is written with the D-pad: up and down change the letter, right
//   starts the next, left takes one away; Green is done and Red gives up.
//
//   While the game waits for the other player of a game over the network, Red
//   gives up.
//
// A USB keyboard's keys are upstream's own. No hardware in here: the tests
// press the same buttons.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sw.h"
#include "swasynio.h"
#include "swinit.h"
#include "swmain.h"
#include "video.h"
#include "pager.h"

#define HOLD_MS   450   // Power held this long is the menu
#define REPEAT_MS 400   // a direction held this long in a menu repeats,
#define EVERY_MS  110   // this often
#define SOON_MS   500   // what was asked for longer ago than this is forgotten

// The game keeps what a key does in here, and in sopwith.cfg, by the key's
// number: Linux's, on the Pager.
int keybindings[NUM_KEYS] = {
	[KEY_PULLUP] = LK_DOWN,
	[KEY_PULLDOWN] = LK_UP,
	[KEY_FLIP] = LK_POWER,
	[KEY_BOMB] = LK_RED,
	[KEY_FIRE] = LK_GREEN,
	[KEY_ACCEL] = LK_RIGHT,
	[KEY_DECEL] = LK_LEFT,
};

// upstream's keys, for a keyboard: , / . B Space H V C X Z S
static const int keyboard[NUM_KEYS] = {
	[KEY_PULLUP] = 51,
	[KEY_PULLDOWN] = 53,
	[KEY_FLIP] = 52,
	[KEY_BOMB] = 48,
	[KEY_FIRE] = 57,
	[KEY_HOME] = 35,
	[KEY_MISSILE] = 47,
	[KEY_STARBURST] = 46,
	[KEY_ACCEL] = 45,
	[KEY_DECEL] = 44,
	[KEY_SOUND] = 31,
};

static const int codes[PB_COUNT] = { LK_UP, LK_DOWN, LK_LEFT, LK_RIGHT, LK_RED, LK_GREEN, LK_POWER };
static const char *const names[PB_COUNT] = { "Up", "Down", "Left", "Right", "Red", "Green", "Power" };

static int mode = MODE_MENU;
static int down[PB_COUNT], pressed_in[PB_COUNT];
static unsigned since[PB_COUNT], repeat_at[PB_COUNT];
static int power_used;                  // it has been the menu, and is no tap any more
static int capture;                     // the game waits for the key that something is to be on
static int want_menu;
static unsigned want_at;
static int want_restart, want_end;      // Ctrl-R and Ctrl-Q of a keyboard
static int breaks, gave_up, leaving;
static int any;
static int kbd, ctrl, shift;
static const char *say;

extern bool isNetworkGame(void);        // src/tcpcomm.c

static unsigned now_ms(void) { return (unsigned)(backend_usec() / 1000); }

// ---- what the game is given -------------------------------------------------------------------

static struct { int code, ch; } queue[64];      // keys, for Vid_GetKey and Vid_GetChar
static unsigned q_in, q_out;
static enum menukey menukeys[16];
static unsigned m_in, m_out;

static void put(int code, int ch)
{
	if (q_in - q_out == 64) return;
	queue[q_in % 64].code = code;
	queue[q_in++ % 64].ch = ch;
}

static void put_menukey(enum menukey k)
{
	if (m_in - m_out < 16) menukeys[m_in++ % 16] = k;
}

// the game's name for what a key does, as upstream looks for it: the first
static int translate(int code)
{
	int i;

	for (i = 1; i < NUM_KEYS; i++)
		if (keybindings[i] && keybindings[i] == code) return i;
	for (i = 1; i < NUM_KEYS; i++)
		if (keyboard[i] == code) return i;
	return KEY_UNKNOWN;
}

void input_forget(void)
{
	memset(keysdown, 0, sizeof(keysdown));
	q_in = q_out = m_in = m_out = 0;
	want_menu = capture = 0;
}

int input_get_mode(void) { return mode; }

void input_mode(int m)
{
	if (m == MODE_FLIGHT) gave_up = 0;      // (a new game)
	if (m == mode) return;
	mode = m;
	menu_over_close();
	q_in = q_out = m_in = m_out = 0;
	want_menu = capture = 0;
	say = NULL;
}

int input_keyboard(void) { return kbd; }

// The game is in its wait for the other player of a game over the network:
// it has said that a flight comes, and has not shown one yet.
int input_waiting(void)
{
	return mode == MODE_FLIGHT && playmode == PLAYMODE_ASYNCH && !video_flown();
}

int input_gave_up(void) { return gave_up; }

// what Ctrl-C is to upstream: the plane goes down, and the game ends with it
void input_leave(void) { leaving = 1; }

int input_any(void)
{
	int was = any;

	any = 0;
	return was;
}

// ---- writing a name ----------------------------------------------------------------------------

// The game takes letters and gives no sign of what it has: this keeps count.
static const char *letters;
static char written[64];
static int nwritten, limit;
static char first;

// where this machine is reached: "172.16.52.1, 192.168.1.20"
static const char *addresses(void)
{
	static char all[64];
	struct ifaddrs *list, *a;

	all[0] = 0;
	if (getifaddrs(&list) < 0) return all;
	for (a = list; a; a = a->ifa_next) {
		char one[INET_ADDRSTRLEN];

		if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
		if (!(a->ifa_flags & IFF_UP) || (a->ifa_flags & IFF_LOOPBACK)) continue;
		if (!inet_ntop(AF_INET, &((struct sockaddr_in *)a->ifa_addr)->sin_addr, one, sizeof(one))) continue;
		if (strlen(all) + strlen(one) + 3 > 44) break;
		if (*all) strcat(all, ", ");
		strcat(all, one);
	}
	freeifaddrs(list);
	return all;
}

static void write_as_typed(const char *s)
{
	for (; *s && nwritten < limit; s++) {
		written[nwritten++] = *s;
		put(0, *s);
	}
}

void Vid_StartTextInput(void)
{
	// (the game asks for two things: the other machine of a game over the
	// network, from its menu, and three letters for a high score)
	int host = playmode == PLAYMODE_UNSET;

	input_mode(MODE_TEXT);
	letters = host ? ".0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-" : "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-";
	first = host ? '1' : 'A';
	limit = host ? 47 : 3;
	nwritten = 0;
	if (!host) return;
	// Most of it is known: where a game was joined the last time, or else
	// the start of this machine's own address.
	if (set.host[0]) write_as_typed(set.host);
	else {
		char own[64], *dot;

		snprintf(own, sizeof(own), "%s", addresses());
		if ((dot = strchr(own, ','))) *dot = 0;
		if ((dot = strrchr(own, '.'))) {
			dot[1] = 0;
			write_as_typed(own);
		}
	}
}

void Vid_StopTextInput(void)
{
	input_mode(MODE_MENU);
}

static void letter(int b)
{
	char last = nwritten ? written[nwritten - 1] : 0, c;
	int n = strlen(letters);

	switch (b) {
	case PB_GREEN:
		put(0, '\n');
		return;
	case PB_RED:
		put(0, 27);
		return;
	case PB_LEFT:
		put(0, '\b');
		if (nwritten) nwritten--;
		return;
	case PB_RIGHT:
		last = 0;
		break;
	}
	if (last) {                             // another letter in its place
		const char *at = strchr(letters, last);
		int i = at ? (int)(at - letters) : 0;

		c = letters[(i + (b == PB_UP ? 1 : n - 1)) % n];
		put(0, '\b');
		nwritten--;
	} else {
		if (nwritten >= limit) return;
		c = first;
	}
	written[nwritten++] = c;
	put(0, c);
}

// ---- the buttons ---------------------------------------------------------------------------------

static void press(int b)
{
	int g;

	switch (mode) {
	case MODE_FLIGHT:
		if (input_waiting()) {
			if (b == PB_RED) gave_up = 1;
			break;
		}
		if (menu_over()) {
			menu_over_press(b);
			break;
		}
		g = translate(codes[b]);
		if (g) keysdown[g] |= KEYDOWN_KEYBOARD | KEYDOWN_WAS_PRESSED;
		break;
	case MODE_MENU:
		if (capture)
			put(codes[b], 0);
		else
			put_menukey(b == PB_UP ? MENUKEY_UP : b == PB_DOWN ? MENUKEY_DOWN
			          : b == PB_GREEN ? MENUKEY_START : b == PB_RED ? MENUKEY_BACK : MENUKEY_NONE);
		break;
	case MODE_TEXT:
		letter(b);
		break;
	}
}

static void button(int b, int on)
{
	int g;

	if (down[b] == on) return;
	down[b] = on;
	if (on) {
		any = 1;
		since[b] = now_ms();
		repeat_at[b] = since[b] + REPEAT_MS;
		pressed_in[b] = mode;
		// (what Power does is known when it is let go, or has been held)
		if (b == PB_POWER) power_used = 0;
		else press(b);
		return;
	}
	g = translate(codes[b]);
	if (g) keysdown[g] &= ~KEYDOWN_KEYBOARD;
	if (b != PB_POWER || power_used || pressed_in[b] != mode) return;
	if (mode == MODE_FLIGHT) {
		if (g && !menu_over()) keysdown[g] |= KEYDOWN_WAS_PRESSED;
	} else if (mode == MODE_MENU && capture)
		put(LK_POWER, 0);
}

static void held(void)
{
	power_used = 1;
	if (pressed_in[PB_POWER] != mode) return;
	if (input_waiting()) gave_up = 1;
	else if (mode == MODE_MENU && capture) put(LK_ESC, 0);
	else if (menu_over()) menu_over_close();
	else if (mode != MODE_TEXT && !menu_open) {
		want_menu = 1;
		want_at = now_ms();
	}
}

// ---- a keyboard -------------------------------------------------------------------------------------

static int key_char(int code, int shifted)
{
	static const char *const rows[4][2] = {
		{ "1234567890-=", "!@#$%^&*()_+" }, { "qwertyuiop[]", "QWERTYUIOP{}" },
		{ "asdfghjkl;'`", "ASDFGHJKL:\"~" }, { "\\zxcvbnm,./", "|ZXCVBNM<>?" },
	};
	static const int from[4] = { 2, 16, 30, 43 };
	int r;

	for (r = 0; r < 4; r++)
		if (code >= from[r] && code < from[r] + (int)strlen(rows[r][0])) return rows[r][shifted][code - from[r]];
	return code == LK_ESC ? 27 : code == 14 ? '\b' : code == 28 || code == 96 ? '\n' : code == 57 ? ' ' : 0;
}

static void key(int code, int on)
{
	int g = translate(code), ch;

	kbd = 1;
	if (code == 29 || code == 97) { ctrl = on; return; }
	if (code == 42 || code == 54) { shift = on; return; }
	if (!on) {
		if (g) keysdown[g] &= ~KEYDOWN_KEYBOARD;
		return;
	}
	any = 1;
	if (ctrl) {
		if (code == 46 || code == 119) {                // C, Break
			if (++breaks >= 3) {
				fprintf(stderr, "user aborted with 3 ^C's\n");
				exit(-1);
			}
		} else if (mode == MODE_FLIGHT && code == 19) want_restart = 1;   // R
		else if (mode == MODE_FLIGHT && code == 16) want_end = 1;         // Q
		return;
	}
	if (mode == MODE_FLIGHT && menu_over()) {
		menu_over_key(code == LK_ESC ? 27 : code == 28 || code == 96 ? '\n' : key_char(code, 1));
		return;
	}
	if (mode == MODE_FLIGHT) {
		if (g) keysdown[g] |= KEYDOWN_KEYBOARD | KEYDOWN_WAS_PRESSED;
		return;
	}
	ch = key_char(code, shift);
	if (mode == MODE_TEXT) {
		if (ch == '\b') { if (nwritten) nwritten--; }
		else if (ch >= ' ' && nwritten < limit) written[nwritten++] = ch;
		if (!ch) return;
	}
	put(code, ch);
}

// Button events were lost, and with them what is held now: nothing is, until
// it is pressed again. A plane that pulls up for ever is the worse mistake.
void input_lost(void)
{
	int g;

	memset(down, 0, sizeof(down));
	for (g = 0; g < NUM_KEYS; g++) keysdown[g] &= ~KEYDOWN_KEYBOARD;
	ctrl = shift = 0;
}

void pager_event(int from_keyboard, int code, int on)
{
	int b;

	(void)from_keyboard;                    // (a keyboard's arrows are the D-pad)
	for (b = 0; b < PB_COUNT; b++)
		if (codes[b] == code) {
			button(b, on);
			return;
		}
	key(code, on);
}

void input_poll(void)
{
	unsigned now;
	int b;

	backend_poll();
	now = now_ms();
	if (down[PB_POWER] && !power_used && now - since[PB_POWER] >= HOLD_MS) held();
	if (mode == MODE_FLIGHT || capture) return;
	for (b = PB_UP; b <= PB_RIGHT; b++)
		if (down[b] && pressed_in[b] == mode && (int)(now - repeat_at[b]) >= 0) {
			repeat_at[b] = now + EVERY_MS;
			if (mode == MODE_TEXT || b == PB_UP || b == PB_DOWN) press(b);
		}
}

// ---- what the game asks -----------------------------------------------------------------------------

// In a flight the game asks for keys once a turn, and takes what it does from
// keysdown[]. Upstream restarts and ends a game from in here, on Ctrl-R and
// Ctrl-Q: so does the Pager's menu.
int Vid_GetKey(void)
{
	int code = 0;

	input_poll();
	if (mode == MODE_FLIGHT) {
		int menu = want_menu && now_ms() - want_at < SOON_MS;

		want_menu = 0;
		if (menu) pager_menu();
		if (want_restart && !isNetworkGame()) {
			want_restart = 0;
			gamenum = starting_level;
			swinitlevel();
		}
		if (want_end && !isNetworkGame()) {
			want_end = 0;
			swrestart();
		}
		want_restart = want_end = 0;
		q_in = q_out = 0;
		return 0;
	}
	// In a menu only the choice of a key asks: the next button is it.
	if (mode == MODE_MENU && !capture) {
		capture = 1;
		Vid_Update();                   // (the line under the picture says so)
	}
	if (q_in != q_out) code = queue[q_out++ % 64].code;
	return code;
}

int Vid_GetChar(void)
{
	int ch = 0;

	input_poll();
	if (mode == MODE_MENU) {
		int menu = want_menu && now_ms() - want_at < SOON_MS;

		if (capture) q_in = q_out = 0;
		capture = want_menu = 0;
		if (menu) {
			pager_menu();
			return 0;
		}
	}
	if (q_in != q_out) ch = queue[q_out++ % 64].ch;
	return ch == '\r' ? '\n' : ch;
}

enum menukey Vid_ControllerMenuKey(void)
{
	capture = 0;
	return m_in != m_out ? menukeys[m_out++ % 16] : MENUKEY_NONE;
}

bool Vid_GetCtrlBreak(void)
{
	input_poll();
	return breaks > 0 || leaving || (gave_up && input_waiting());
}

const char *Vid_KeyName(int code)
{
	static char name[12];
	int b, ch;

	// (a key that there is none for: flying home is in the Pager's menu)
	if (!code) return "Menu";
	for (b = 0; b < PB_COUNT; b++)
		if (codes[b] == code) return names[b];
	if (code == LK_ESC) return "Escape";    // (the game looks for this name)
	if (code == 57) return "Space";
	if (code == 28) return "Return";
	ch = key_char(code, 0);
	if (ch > ' ') snprintf(name, sizeof(name), "%c", ch >= 'a' && ch <= 'z' ? ch - 32 : ch);
	else snprintf(name, sizeof(name), "Key %d", code);
	return name;
}

// ---- the line under the picture ---------------------------------------------------------------------

void input_say(const char *line) { say = line; }

const char *input_line(void)
{
	static char line[SEEN_W / 8 + 1];
	int battery;

	if (say) return say;
	if (menu_over()) return "\x18\x19 choose   \1 take   \2 back      The game goes on";
	if (mode == MODE_TEXT) return "\x18\x19 letter   \x1a next   \x1b delete   \1 done   \2 give up";
	if (input_waiting()) {
		if (asynmode != ASYN_LISTEN) {
			// (it is found: next time it need not be written)
			if (asynhost && strcmp(asynhost, set.host)) {
				snprintf(set.host, sizeof(set.host), "%s", asynhost);
				settings_save();
			}
			return "\2 give up";
		}
		snprintf(line, sizeof(line), "This Pager: %s   \2 give up", addresses());
		return line;
	}
	if (capture) return "Press the button for it.   Power, held: leave it";
	if (!menu_open) return "\x18\x19 choose   \1 take   \2 back      Power, held: Pager";
	battery = backend_battery();
	if (battery < 0) return "\x18\x19 choose   \1 take   \2 back";
	snprintf(line, sizeof(line), "\x18\x19 choose   \1 take   \2 back      Battery %d%%", battery);
	return line;
}
