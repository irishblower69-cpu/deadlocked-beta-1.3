// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Saves of this game from a PCSX2 memory card. The port keeps a card as a folder of the files the
// game wrote on it, so a save is the same file on both: it is found on the card and copied.
// Reads a card file (.ps2, with or without its spare bytes), a save export (.psu) and a card kept
// as a folder (the folder, or any file in it). Also writes the port's saves as a card for PCSX2.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace deadrac::program {

// The folder this game's saves have on a memory card (its disc's name first).
inline constexpr std::string_view kSaveFolder = "BASCUS-97465RATCHET";

// The slots of the game's own Load and Save menus: save0.bin to save4.bin.
inline constexpr int kSaveSlots = 5;

// One used slot found on a card.
struct Ps2Save {
    int slot = 0;                    // 0 on: the number in save<N>.bin
    std::string date;                // "2026-12-27 20:15", empty when the card has none
    std::vector<std::uint8_t> data;  // The file.
};

// What reading a card found.
struct Ps2Card {
    std::string error;           // Why nothing can be loaded, for the player; empty when some can.
    std::vector<Ps2Save> saves;  // The used slots, in order.
    std::map<std::string, std::vector<std::uint8_t>> files;  // Every file of the save's folder.
};

// Reads this game's saves from the file at `path`. Changes nothing.
[[nodiscard]] Ps2Card read_ps2_saves(const std::filesystem::path& path);

// The memory cards in PCSX2's folder `memcards`, by name: card files, and cards kept as folders.
[[nodiscard]] std::vector<std::filesystem::path> find_ps2_cards(
    const std::filesystem::path& memcards
);

// Writes the saves of the card folder `cards` for PCSX2 into the folder `to`: as a new 8 MB memory
// card, Deadlocked.ps2, and as a save export for memory card tools, Deadlocked.psu. Returns why it
// could not, empty when it did.
[[nodiscard]] std::string write_ps2_card(
    const std::filesystem::path& cards, const std::filesystem::path& to
);

// Whether `data` is a save file of the game with something saved in it.
[[nodiscard]] bool used_save(const std::vector<std::uint8_t>& data);

// Whether slot `slot` of the card folder `cards` holds a save.
[[nodiscard]] bool slot_used(const std::filesystem::path& cards, int slot);

// Copies the card folder `cards` to saves-backup beside it, then puts `save` in its slot `slot`;
// what else the game needs there comes from `card` when it is missing. Returns why it could not,
// empty when it did; `backup` is where the copy is (empty when there was nothing to copy).
[[nodiscard]] std::string load_ps2_save(
    const std::filesystem::path& cards,
    const Ps2Card& card,
    const Ps2Save& save,
    int slot,
    std::filesystem::path& backup
);

// As load_ps2_save, for every save of `card` at once, each into the slot it has on the card. The
// slots the card has no save for stay as they are.
[[nodiscard]] std::string load_all_ps2_saves(
    const std::filesystem::path& cards, const Ps2Card& card, std::filesystem::path& backup
);

}  // namespace deadrac::program
