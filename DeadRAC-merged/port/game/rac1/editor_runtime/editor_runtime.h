// SPDX-License-Identifier: MIT
// Copyright (c) 2026 the OpenRAC contributors
//
// The player of what DeadRAC Editor packs with a map, built into Ratchet & Clank's program
// (built_in_mods.cpp): its cutscenes (cutscenes.cpp, DeadRAC Editor's docs/CUTSCENE_FORMAT.md) and
// the behaviours given to its objects (behaviours.cpp, DeadRAC Editor's docs/BEHAVIOUR_FORMAT.md).
// Both read only the files a map's pack holds (deadrac_api.pack_folder), so a level without them is
// left as the game has it.

#pragma once

#include "deadrac/deadrac_mod.h"

namespace deadrac::editor_runtime {

// Fills `info` with the mod interface version this player was built for, its id and its version.
void query(deadrac_mod_info* info);

// Starts the cutscene player and the behaviours on the port's interface `api` for the mod handle
// `mod`. Returns 0 when it loaded, 1 when it refused, as load_built_in returns.
int load(const deadrac_api* api, deadrac_mod* mod);

}  // namespace deadrac::editor_runtime
