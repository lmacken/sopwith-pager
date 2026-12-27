// config.h - what upstream's configure would have written, for the Pager
//
// Copyright (C) 2026 Luke Macken
// GNU General Public License version 2 or later; see COPYING.md.
#ifndef CONFIG_H
#define CONFIG_H

#define PACKAGE_NAME    "SDL Sopwith"
#define PACKAGE_TARNAME "sdl-sopwith"
#define PACKAGE_VERSION "2.9.0"
#define PACKAGE_STRING  PACKAGE_NAME " " PACKAGE_VERSION

#define HAVE_STDBOOL_H   1
#define HAVE_ISATTY      1
#define HAVE_NETINET_IN_H 1

// (no file of high scores for the whole system: they are kept beside the game)
#define HISCORES_PATH ""

#endif
