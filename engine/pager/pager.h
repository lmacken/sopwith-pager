// pager.h - SDL Sopwith on the WiFi Pineapple Pager: who does what
//
// Upstream keeps everything that touches a machine out of the game, in src/sdl.
// This is that layer again, for the Pager:
//
//   pager_main.c      the program's entry, its own options, starting again
//   pager_video.c     the game's picture -> the panel's; the clock; where files are
//   pager_input.c     buttons (and a USB keyboard) -> the game's keys and menus
//   pager_sound.c     the PC speaker -> what a buzzer is sent
//   pager_menu.c      the menu that Power opens, and the Pager's own settings
//   pager_feel.c      lights and motor, from what happens in the game
//   and one of two backends:
//   pager_device.c    the Pager's panel, buttons, buzzer, lights and motor
//   pager_headless.c  none of them, and a clock of its own: for the tests
//
// The game's own files have a few lines more than upstream's, each between
// #ifdef PAGER and #endif; engine/UPSTREAM lists them.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.
#ifndef PAGER_H
#define PAGER_H

#include <stdint.h>

// The panel is 222x480 in RGB565, and mounted on its side: it is looked at as
// 480x222. A row of it is a column as seen, from the bottom up.
#define PANEL_W 222
#define PANEL_H 480
typedef uint16_t panel_image[PANEL_H][PANEL_W];

// As seen. The game's picture is 200 rows high: 11 are left above it, and 11
// below, where a line says what the buttons do in a menu.
#define SEEN_W  PANEL_H
#define SEEN_H  PANEL_W
#define VIEW_H  200
#define VIEW_TOP ((SEEN_H - VIEW_H) / 2)
#define WIDE    SEEN_W          // a flight's picture, if the setting says so
#define NARROW  320             // upstream's, and every other picture

enum { PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_RED, PB_GREEN, PB_POWER, PB_COUNT };

// Linux's numbers for the buttons. (Its header cannot be used beside the
// game's: both have a KEY_HOME.)
#define LK_ESC   1
#define LK_UP    103
#define LK_LEFT  105
#define LK_RIGHT 106
#define LK_DOWN  108
#define LK_POWER 116
#define LK_RED   0x130          // BTN_SOUTH
#define LK_GREEN 0x131          // BTN_EAST

// ---- a backend -----------------------------------------------------------------------

int backend_args(int argc, char **argv);        // takes its own options out
void backend_init(void);
void backend_exit(void);                        // also from a signal: system calls only
void backend_again(void);                       // before the program starts itself again
uint64_t backend_usec(void);
void backend_sleep(unsigned usec);
void backend_poll(void);                        // calls pager_event
panel_image *backend_frame(void);               // to draw into
void backend_present(void);                     // show that
void backend_vibrate(int ms);
// pad: up down left right, each 0xRGB with 0 or 1 for a colour; the two buttons' lamps: 0 or 1
void backend_lights(const uint16_t pad[4], int green, int red);
int backend_battery(void);                      // percent, or -1
int backend_sound_init(void);                   // starts asking for periods
void backend_sound_exit(void);
unsigned backend_seed(void);                    // 0: as the game chooses
int backend_restarts(void);                     // after an error the game starts again

// ---- what a backend calls -------------------------------------------------------------

void pager_event(int keyboard, int code, int on);   // Linux's number for a key
void input_lost(void);                          // events were lost: nothing is held
const char *pager_state(void);                  // where the game is, for logs and tests

#define SND_RATE   16000        // every sample is an interrupt: no more than needed
#define SND_PERIOD 128          // samples, 8 ms
int pager_sound_period(int16_t *out);           // 0: there is nothing to hear
void pager_sound_wait(void);                    // until there may be again

// ---- between the parts ----------------------------------------------------------------

// pager_main.c
extern const char *pager_home;                  // where settings and scores are kept, with a / at its end
void pager_again(void);                         // start the program again, at its title, if the backend can

// pager_video.c
extern int pager_width;                         // of the picture that is being drawn
extern unsigned video_strays;                   // times the game drew outside its picture
void video_pause(int on);                       // the game's clock stands still
int video_ready(void);
int video_flown(void);                          // the game has shown a flight since it said one comes

// pager_input.c
enum { MODE_FLIGHT, MODE_MENU, MODE_TEXT };
void input_mode(int mode);
int input_get_mode(void);
void input_poll(void);                          // looks at the buttons
void input_forget(void);                        // what is held does nothing until it is pressed again
int input_keyboard(void);                       // a USB keyboard is being used
int input_waiting(void);                        // the game waits for the other player, and Red ends that
int input_gave_up(void);                        // and it did
void input_leave(void);                         // upstream's Ctrl-C: the plane goes down and the game ends
int input_any(void);                            // a button has been pressed since the last call
const char *input_line(void);                   // what the buttons do now, for the line under the picture
void input_say(const char *line);             // instead of that, until something else is shown

// pager_sound.c
void sound_pause(int on);

// pager_menu.c
struct settings {
	int volume;             // 0 to 3
	int vibrate, lights;
	int wide;               // a flight uses the whole panel
	char host[48];          // the last one that a game was joined at
};
extern struct settings set;
extern int menu_open;
void settings_load(void);
void settings_save(void);
void pager_menu(void);                          // Power, held
int menu_over(void);                            // it lies over a flight that goes on: a game over the network
void menu_over_close(void);
void menu_over_press(int button);               // PB_UP, PB_DOWN, PB_GREEN, PB_RED
void menu_over_key(int ch);                     // a keyboard's
const char *menu_over_line(int i, int *at);     // its lines; *at: the chosen one

// pager_feel.c
void feel(int flight);                          // once for each picture

// pager_pilot.c (in the tests' program only)
void pilot_start(int levels);
void pilot_picture(int frame);

#endif
