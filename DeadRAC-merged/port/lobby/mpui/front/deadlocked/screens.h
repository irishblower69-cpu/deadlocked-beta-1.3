// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The screens Deadlocked has of its own, after the disc's pages of the same names (look.h).

#pragma once

#include <string_view>

#include "mpui/front/chrome.h"
#include "mpui/front/front.h"

namespace deadrac::lobbyui::front::deadlocked {

Frame draw_online_page(Front& front, std::string_view title);
Frame draw_create_page(Front& front, std::string_view title);
Frame draw_staging_page(Front& front, std::string_view title);
// The campaign with others, in the place of the disc's local one.
Frame draw_coop_page(Front& front, std::string_view title);
Frame draw_coop_host_page(Front& front, std::string_view title);
Frame draw_coop_staging_page(Front& front, std::string_view title);
// An open game's row in FIND GAME.
void draw_game_row(Front& front, const ListRow& row, const deadrac_front_game& game);

}  // namespace deadrac::lobbyui::front::deadlocked
