// SPDX-License-Identifier: GPL-3.0-or-later
//
// The .dll mods (game/common/dll_mods.h) with real libraries (dll_mods_test_mod.c) in the folder
// OPENRAC_TEST_DLL_MODS: a good one goes on beside one that crashes, and each kind that cannot
// load is refused with its hooks taken back. The crash handler is on, as in the game.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "dll_mods.h"
#include "openrac/guest.h"
#include "openrac/memory.h"
#include "rac4/mod_api.h"

namespace {
int g_level_now = -1;
int g_failed = 0;
std::uint32_t g_player_now = 0;
template <typename T>
T at(std::uint32_t address) {
    T v;
    std::memcpy(&v, openrac_guest_base + address, sizeof v);
    return v;
}
void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += ok ? 0 : 1;
}
}  // namespace

int main() {
    std::filesystem::remove(OPENRAC_TEST_DLL_MODS "/on-off.txt");
    openrac::runtime::Memory::create();
    openrac::runtime::install_crash_handler();
    openrac::dll_mods::Game game;
    game.ram = openrac_guest_base;
    game.ram_size = GUEST_RAM_SIZE;
    game.loaded_level = [] { return g_level_now; };
    game.player = [] { return g_player_now; };
    game.function = [](const char* n) { return std::strcmp(n, "known") == 0 ? &g_failed : static_cast<void*>(nullptr); };
    check(openrac::dll_mods::load("no such folder", game) == "0 loaded", "a folder that is not there");
    const std::string line = openrac::dll_mods::load(OPENRAC_TEST_DLL_MODS, game);
    check(line == "4 loaded, 6 not", line.c_str());
    const auto tick = [] { openrac::dll_mods::frame_start(); openrac::dll_mods::frame_end(); };
    tick();
    check(at<int>(0x34) == 0, "no level yet: no level hook");
    g_level_now = 1;
    g_player_now = 0x1000;
    const float place[3] = {1, 2, 3}, health = 50;
    std::memcpy(openrac_guest_base + 0x10A0, place, 12);
    std::memcpy(openrac_guest_base + 0x1000 + 0x2E20, &health, 4);
    tick();
    tick();
    check(at<int>(0x10) == 3 && at<int>(0x30) == 3, "the good mod ran every tick");
    check(at<int>(0x14) == 1, "the crashing mod ran once and is off");
    check(at<int>(0x18) == 0 && at<int>(0x1C) == 0 && at<int>(0x24) == 0 && at<int>(0x30 + 0) == 3, "refused mods' hooks never ran");
    check(at<int>(0x34) == 1 && at<Rac4LevelEvent>(0x40).level == 1 && at<Rac4LevelEvent>(0x40).previous == -1, "one level load");
    const auto p = at<Rac4PlayerEvent>(0x60);
    check(p.level == 1 && p.player == 0x1000 && p.position[2] == 3 && p.health == 50, "the player");
    check(at<float>(0x1000 + 0x2E20) == 50, "events are copies");
    check(at<int>(0x90) == 1, "bad addresses and pointers are refused");
    // The switches: k0 and k6 (version 1) on, k1 crashed, k7 off until turned on.
    const auto sw = openrac::dll_mods::switches();
    check(sw.size() == 4 && sw[0].on && sw[1].crashed && !sw[1].on && sw[2].on && !sw[3].on, "the switches at start");
    check(sw[0].group == "Group" && sw[2].name == "one" && sw[2].group.empty(), "names and groups");
    check(at<int>(0x28) == 3 && at<int>(0x2C) == 0, "a version 1 mod runs, one that is off does not");
    openrac::dll_mods::set_on(0, false);
    check(at<int>(0xB0) == 2, "told it is off");
    openrac::dll_mods::set_on(3, true);
    openrac::dll_mods::set_on(1, true);
    openrac::dll_mods::set_on(9, true);
    check(at<int>(0xB0) == 1, "told it is on");
    tick();
    check(at<int>(0x10) == 3 && at<int>(0x2C) == 1 && at<int>(0x14) == 1, "switched while running");
    openrac::dll_mods::unload();
    check(at<int>(0xA0) == 2, "on_unload of all but the crashed mod");
    // Loaded again, as at the next start (the test mods' libraries are still in).
    check(openrac::dll_mods::load(OPENRAC_TEST_DLL_MODS, game) == "8 loaded, 6 not", "a second load");
    const auto again = openrac::dll_mods::switches();
    check(!again[4].on && again[5].on && again[6].on && again[7].on, "the switches are remembered");
    std::printf("%s\n", g_failed == 0 ? "PASS" : "FAILED");
    return g_failed;
}
