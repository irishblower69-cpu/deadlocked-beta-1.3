/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The game's C symbols that program/control.cpp reads (deadrac/game_host.h), for the
 * control_protocol test: a game of three levels with no play table until the test sets one.
 */

#include <stddef.h>

#include "deadrac/game_host.h"

/* The game the ready line names. */
const deadrac_game_info deadrac_game =
    {"rac1-pal", "Ratchet & Clank (PAL)", "rac1", "SCES_000.00", 50, NULL, 60};

/* Three levels, named so that a level's name in a status line shows which one it is. */
static const char* const level_names[] = {"zero", "one", "two"};

/* The front end the level checks read. */
static const deadrac_front_end front_end = {.levels = 3, .level_names = level_names};

/* What program/control.cpp reads the front end through. */
const deadrac_front_end* deadrac_game_front_end = &front_end;

/* No named map runs. */
const struct deadrac_map_config* deadrac_game_map = NULL;

/* The test sets its own play table. */
const deadrac_game_play* deadrac_game_play_host = NULL;

/* The developer tools, which only the windowed build reads. */
const deadrac_game_tools* deadrac_game_tools_host = NULL;
