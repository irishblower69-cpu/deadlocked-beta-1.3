// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Keyboard and mouse for Up Your Arsenal (docs/port/KEYBOARD_MOUSE.md), built into the port, as
// Ratchet & Clank's and Going Commando's are (game/rac2/keyboard_mouse/keyboard_mouse.h): the two
// entries a mod's library would export.

#pragma once

#include "deadrac/deadrac_mod.h"

namespace deadrac::keyboard_mouse {

// The mod's id and version (deadrac_mod_query).
void query(deadrac_mod_info* info);

// Loads it (deadrac_mod_load): 0 when it loaded.
int load(const deadrac_api* api, deadrac_mod* mod);

}  // namespace deadrac::keyboard_mouse
