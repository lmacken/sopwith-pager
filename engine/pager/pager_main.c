// pager_main.c - where the program starts (in place of sdl/main.c)
//
//   --home DIR     where sopwith.cfg, hiscores.txt and pager.cfg are kept
//                  (default: where the program is started from)
//
// The rest of the command line is the game's: see doc/sopwith.6.
//
// Upstream ends the program where a game over the network ends, or cannot
// begin. On the Pager that is where the game starts again, at its title.
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "sw.h"
#include "swmain.h"
#include "pager.h"

const char *pager_home = "";

static char **again;            // the command line, without what chose a game

void pager_again(void)
{
	int fd;

	fflush(NULL);
	if (!backend_restarts() || !again) return;
	backend_sound_exit();
	backend_again();
	// (the panel, the buttons, the buzzer, and a socket that still listens)
	for (fd = 3; fd < 256; fd++) close(fd);
	execv(again[0], again);
	perror(again[0]);
	_exit(1);
}

#ifdef PAGER
// A game over the network has ended, and upstream ends the program with it
// (src/swend.c).
void pager_ended(void) { pager_again(); }
#endif

int main(int argc, char **argv)
{
	static char home[300];
	int i, n = 1, m = 1;

	// (the other player of a game over the network has gone: the game finds
	// that out when it reads, and says so)
	signal(SIGPIPE, SIG_IGN);
	again = calloc(argc + 1, sizeof(*again));
	again[0] = argv[0];
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (!strcmp(a, "-n") || !strcmp(a, "-s") || !strcmp(a, "-c") || !strcmp(a, "-l")) continue;
		if (!strcmp(a, "-j")) { i++; continue; }
		again[m++] = argv[i];
	}

	argc = backend_args(argc, argv);
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--home") && i + 1 < argc) {
			const char *dir = argv[++i];

			snprintf(home, sizeof(home), "%s%s", dir, *dir && dir[strlen(dir) - 1] != '/' ? "/" : "");
			pager_home = home;
		} else
			argv[n++] = argv[i];
	}
	argv[n] = NULL;
	return swmain(n, argv);
}
