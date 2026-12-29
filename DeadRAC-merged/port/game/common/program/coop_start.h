// SPDX-License-Identifier: GPL-3.0-or-later
//
// Starts an online co-op game (program/coop.h) from the running one, for the menu's Co-op tab: a second
// copy of the game is started with --coop-host or --coop-join and waits for the other player without a
// window. This copy shows how it goes and closes once the two are connected.

#pragma once

#include <string>
#include <vector>

namespace deadrac::program::coop_start {

enum class Stage { Idle, Waiting, Connected, Failed };

struct Status {
    Stage stage = Stage::Idle;
    bool hosting = false;
    std::string code;  // the join code, when hosting
    std::string line;  // the last thing the waiting copy said
};

bool host();
// `address` is a name or an IPv4 address, with :PORT if it is not the usual one.
bool join(const std::string& address, const std::string& code);
void cancel();
// Reads how it goes; call it each frame while the menu shows it.
const Status& poll();

// This PC's addresses a friend can use, Tailscale's first.
const std::vector<std::string>& addresses();

}  // namespace deadrac::program::coop_start
