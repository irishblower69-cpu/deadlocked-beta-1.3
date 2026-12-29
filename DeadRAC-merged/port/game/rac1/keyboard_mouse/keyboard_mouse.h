// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Keyboard and mouse for Ratchet & Clank (docs/port/KEYBOARD_MOUSE.md), built into the port. It
// loads through the mod interface as a mod with no library (game/common/mods.h, BuiltIn): these
// are the two entries a mod's library would export, by names of their own.

#pragma once

#include "deadrac/deadrac_mod.h"

namespace deadrac::keyboard_mouse {

// The mod's id and version (deadrac_mod_query).
void query(deadrac_mod_info* info);

// Loads it (deadrac_mod_load): 0 when it loaded.
int load(const deadrac_api* api, deadrac_mod* mod);

}  // namespace deadrac::keyboard_mouse
