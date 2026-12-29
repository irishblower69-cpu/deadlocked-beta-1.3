// SPDX-License-Identifier: GPL-3.0-or-later
//
// Online co-op in lockstep. Both PCs run every tick of the same two-player game from the first one on;
// each tick waits for both players' pads, so nothing else of the game has to be sent. What could make
// two copies differ is fixed: the clock and the memory card are the host's, the sound advances with the
// game's ticks (sound.cpp), the mouse turns the camera through the pad's stick and code mods are off.

#pragma once

#include <filesystem>
#include <string>

namespace deadrac::program::coop {

struct Request {
    int host_port = 0;           // --coop-host PORT: wait for a friend on this UDP port
    std::string join;            // --coop-join ADDRESS[:PORT]
    std::string code;            // --coop-code CODE: the host's join code (the host may leave it out)
    std::filesystem::path cards;  // the co-op game's own memory card folder
};

// Finds the other player and agrees on the start: blocks until both are ready. Returns false with why
// not. A joined run's card folder is replaced by the host's files.
bool connect(const Request& request, std::string& why);

// After each game tick: sends this player's pad and waits for the other's.
void tick();
// How much longer each tick lasts while this copy runs ahead of the other: 1 or a little more.
float stretch();
// What to show over the picture: the friend left, or the two games came apart. Empty for nothing.
std::string notice();

// Tells the other player this one has left.
void close();

}  // namespace deadrac::program::coop
