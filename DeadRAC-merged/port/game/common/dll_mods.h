// SPDX-License-Identifier: GPL-3.0-or-later
//
// Code mods as single .dll files in one folder (--dll-mods DIR), against sdk/include/rac4/mod_api.h.
// Beside the mods of mods.h, which need a folder, a manifest and a list each. Game thread only.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace deadrac::dll_mods {

// What the mods reach of the game.
struct Game {
    std::uint8_t* ram = nullptr;  // PS2 address 0
    std::size_t ram_size = 0;
    int (*loaded_level)() = nullptr;                // -1 for none
    std::uint32_t (*player)() = nullptr;            // the player's block; 0 while there is none
    void* (*function)(const char* name) = nullptr;  // null when there is none of that name
    void (*sync)() = nullptr;  // called each tick and at the end: brings set_on what the menu says
};

// One mod's switch.
struct Switch {
    std::string name;
    std::string group;
    bool on = false;
    bool crashed = false;  // off, and cannot be turned on again
    // Its slider, in percent; no name for none.
    std::string value_name;
    int value = 0, minimum = 0, maximum = 0, step = 1;
};

// The loaded mods' switches, in their order.
std::vector<Switch> switches();
// Turns the mod of that place in switches() on or off and remembers it; nothing when it is so already.
void set_on(std::size_t index, bool on);
// Moves the slider of that mod and remembers it; nothing when it is there already.
void set_value(std::size_t index, int value);

// Adds a switch of the program's own, remembered with the mods' under `key`: `changed` is called with
// how it stands, now and at each change. After load().
void add_switch(
    const std::string& key, const std::string& name, bool on, void (*changed)(bool on)
);

// Loads each .dll of `folder`, by name. Returns the line for the session's header.
std::string load(const std::filesystem::path& folder, const Game& game);
// Takes the switches a last time, then calls the mods' on_unload, last loaded first. The libraries stay loaded: the program ends.
void unload();

// True while a mod is loaded.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): one flag, tested each tick
extern bool g_any;
void run_frame_start();
void run_frame_end();

// Before the game's next tick, and after each one. One flag test with no mod loaded.
inline void frame_start() {
    if (g_any) {
        run_frame_start();
    }
}
inline void frame_end() {
    if (g_any) {
        run_frame_end();
    }
}

}  // namespace deadrac::dll_mods
