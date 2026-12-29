// SPDX-License-Identifier: MIT
// Copyright (c) 2026 the OpenRAC contributors
//
// The built-in editor runtime's entry (editor_runtime.h): it loads through the mod interface, as a
// mod with its own manifest, and starts the cutscene player and the behaviours.

#include "editor_runtime.h"

#include "deadrac/mod.hpp"

namespace editor_runtime {
// Starts the cutscene player (cutscenes.cpp).
void cutscenes_load(deadrac::Mod& mod);
// Starts the behaviours of the map's objects (behaviours.cpp).
void behaviours_load(deadrac::Mod& mod);
}  // namespace editor_runtime

namespace {

// Starts both parts of the runtime on `mod`; load_built_in calls it at the mod's load.
void start(deadrac::Mod& mod) {
    editor_runtime::cutscenes_load(mod);
    editor_runtime::behaviours_load(mod);
}

}  // namespace

namespace deadrac::editor_runtime {

void query(deadrac_mod_info* info) {
    info->api_major = OPENRAC_MOD_API_MAJOR;
    info->api_minor = OPENRAC_MOD_API_MINOR;
    info->id = "editor-runtime";
    info->version = "1.0.0";
}

int load(const deadrac_api* api, deadrac_mod* mod) {
    return deadrac::detail::load_built_in(api, mod, "editor-runtime", start);
}

}  // namespace deadrac::editor_runtime
