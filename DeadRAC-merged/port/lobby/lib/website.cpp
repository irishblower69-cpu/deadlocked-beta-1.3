// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The project's page in the player's browser (deadrac/website.h).

#include "deadrac/website.h"

#include <cstdlib>

#include "deadrac/game_host.h"
#include "platform/show_folder.h"

extern "C" int deadrac_website_open(void) {
    static constexpr const char* kPage = "https://github.com/irishblower69-cpu/deadlocked-beta-1.40";

    if (std::getenv("OPENRAC_HIDDEN") != nullptr) {
        deadrac_game_warn("website: a hidden game does not open the page");
        return 1;
    }

    return deadrac::platform::show_page(kPage) ? 1 : 0;
}
