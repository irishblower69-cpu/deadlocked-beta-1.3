// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Reads a save from a made-up memory card laid out as the console leaves one: the count of a
// folder's entries is in its entry in the folder above, and its own "." entry has 0.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "program/ps2_saves.h"

namespace {

constexpr std::size_t kPage = 512, kSpare = 16, kCluster = 2 * kPage;
constexpr std::uint32_t kFirst = 41, kUsed = 1u << 31, kLast = 0xFFFFFFFF;

struct Card {
    std::vector<std::uint8_t> clusters = std::vector<std::uint8_t>(kCluster * 8192);

    void word(std::size_t at, std::uint32_t v) { std::memcpy(clusters.data() + at, &v, 4); }

    // Entry `n` of the folder at cluster `folder`: its data starts at `cluster`.
    void entry(
        std::uint32_t folder, int n, std::uint16_t mode, std::uint32_t length,
        std::uint32_t cluster, std::string_view name
    ) {
        // Two entries to a cluster; the folders here lie in clusters one after the other.
        const std::size_t at = (kFirst + folder) * kCluster + 512 * static_cast<std::size_t>(n);

        word(at, mode);
        word(at + 4, length);
        word(at + 16, cluster);
        std::memcpy(clusters.data() + at + 0x40, name.data(), name.size());
    }

    // The clusters `first` to `last` follow each other in the card's table (cluster 9 on).
    void chain(std::uint32_t first, std::uint32_t last) {
        for (std::uint32_t c = first; c <= last; ++c) {
            word(9 * kCluster + 4 * c, c == last ? kLast : kUsed | (c + 1));
        }
    }
};

int check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what);
    }
    return ok ? 0 : 1;
}

void write(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

// Saves written for PCSX2 are read back the same, from the card and from the export; and a card
// kept as a folder is read whichever part of it is picked.
int check_converter() {
    using deadrac::program::read_ps2_saves;
    const auto top = std::filesystem::temp_directory_path() / "deadrac_ps2_convert_test";
    const auto mine = top / "cards";
    const auto game = mine / "BASCUS-97465RATCHET";
    int failed = 0;

    std::filesystem::remove_all(top);
    failed += check(
        !deadrac::program::write_ps2_card(mine, top / "out").empty(), "no saves: nothing is written"
    );

    // Five slots, the third never used, and other files whose sizes end inside a cluster.
    for (int slot = 0; slot < 5; ++slot) {
        std::vector<std::uint8_t> save(49080);
        const std::uint32_t head[]{0x910C, 0x31C, 0x9104};

        for (std::size_t i = 28; i < save.size(); ++i) {
            save[i] = static_cast<std::uint8_t>(i * 7 + i / 251 + static_cast<std::size_t>(slot));
        }

        std::memcpy(save.data(), head, sizeof head);
        std::memset(save.data() + 0x18, slot == 2 ? 0xFF : slot, 4);
        write(game / ("save" + std::to_string(slot) + ".bin"), save);
    }

    write(game / "icon.sys", std::vector<std::uint8_t>(964, 3));
    write(game / "patch.bin", std::vector<std::uint8_t>(65536, 9));
    write(game / "BASCUS-97465RATCHET", std::vector<std::uint8_t>(29696, 5));
    write(game / "_pcsx2_index", {1, 2, 3});

    const auto want = read_ps2_saves(game);

    failed += check(want.saves.size() == 4, "the game's own folder: four used slots");
    failed += check(want.files.size() == 8, "PCSX2's notes are not taken");
    failed += check(
        deadrac::program::write_ps2_card(mine, top / "out").empty(), "the saves are written"
    );
    failed += check(
        std::filesystem::file_size(top / "out" / "Deadlocked.ps2") == 8650752, "an 8 MB card"
    );

    for (const char* name : {"Deadlocked.ps2", "Deadlocked.psu"}) {
        const auto back = read_ps2_saves(top / "out" / name);

        failed += check(back.error.empty() && back.files == want.files, name);
        failed += check(back.saves.size() == 4 && !back.saves[0].date.empty(), "its slots have dates");
    }

    // The same saves in a card kept as a folder.
    const auto card = top / "Mcd001.ps2";

    std::filesystem::create_directories(card);
    std::filesystem::copy(mine, card, std::filesystem::copy_options::recursive);
    write(card / "_pcsx2_superblock", std::vector<std::uint8_t>(8192, 1));
    write(card / "BASLUS-00000OTHER" / "file", {1});

    for (const auto& picked :
         {card, card / "_pcsx2_superblock", card / "BASCUS-97465RATCHET",
          card / "BASCUS-97465RATCHET" / "icon.sys", card / "BASLUS-00000OTHER" / "file"}) {
        failed += check(read_ps2_saves(picked).files == want.files, picked.string().c_str());
    }

    write(top / "Mcd002.ps2", {1});
    write(top / "notes.txt", {1});
    failed += check(deadrac::program::find_ps2_cards(top).size() == 2, "both kinds of card are found");

    // A save goes into an empty place with the game's files, but one slot by itself does not.
    std::filesystem::path backup;
    const auto fresh = top / "fresh";
    const auto alone = read_ps2_saves(game / "save1.bin");
    deadrac::program::Ps2Card one;

    one.saves = {alone.saves[0]};
    failed += check(
        !deadrac::program::load_ps2_save(fresh, one, one.saves[0], 0, backup).empty(),
        "one slot alone needs the game's files"
    );
    failed += check(
        deadrac::program::load_ps2_save(fresh, want, want.saves[1], 3, backup).empty()
            && deadrac::program::slot_used(fresh, 3) && !deadrac::program::slot_used(fresh, 0),
        "a save goes into the slot chosen only"
    );
    // Every save at once, each into its own slot; slot 2 is used here and not on the card.
    write(fresh / "BASCUS-97465RATCHET" / "save2.bin", want.saves[0].data);
    failed += check(
        deadrac::program::load_all_ps2_saves(fresh, want, backup).empty(), "all saves are converted"
    );
    const auto now = read_ps2_saves(fresh);

    failed += check(now.saves.size() == 5, "all slots are used now");
    failed += check(
        now.files.at("save0.bin") == want.files.at("save0.bin")
            && now.files.at("save3.bin") == want.files.at("save3.bin")
            && now.files.at("save2.bin") == want.files.at("save0.bin"),
        "each save is in its own slot, the others stay"
    );
    failed += check(
        std::filesystem::exists(backup / "BASCUS-97465RATCHET" / "save3.bin"), "the backup is made"
    );
    std::filesystem::remove_all(card / "BASCUS-97465RATCHET");
    failed += check(!read_ps2_saves(card).error.empty(), "a card without the game says so");
    std::filesystem::remove_all(top);

    return failed;
}

}  // namespace

int main() {
    Card card;

    std::memcpy(card.clusters.data(), "Sony PS2 Memory Card Format 1.2.0.0", 35);
    card.word(0x28, kPage | (2u << 16));
    card.word(0x30, 8192);
    card.word(0x34, kFirst);
    card.word(0x3C, 0);
    card.word(0x50, 8);
    // The table's first 256 clusters are in cluster 9.
    card.word(8 * kCluster, 9);

    // The root (clusters 0 and 1): ".", "..", a deleted entry of the same name, the save's folder.
    card.chain(0, 1);
    card.entry(0, 0, 0x8427, 4, 0, ".");
    card.entry(0, 1, 0xA426, 0, 0, "..");
    card.entry(0, 2, 0x0427, 3, 2, "BASCUS-97465RATCHET");
    card.entry(0, 3, 0x8427, 4, 2, "BASCUS-97465RATCHET");

    // The save's folder (clusters 2 and 3), with 0 in its own entry as on a real card.
    card.chain(2, 3);
    card.entry(2, 0, 0x8427, 0, 0, ".");
    card.entry(2, 1, 0x8427, 0, 0, "..");
    card.entry(2, 2, 0x8497, 49080, 4, "save0.bin");
    card.entry(2, 3, 0x8497, 49080, 60, "save1.bin");

    // Slot 0 is used (its level is 7), slot 1 never was (-1).
    for (const auto& [first, level] : {std::pair{4u, 7u}, std::pair{60u, 0xFFFFFFFFu}}) {
        const std::size_t at = (kFirst + first) * kCluster;

        card.chain(first, first + 47);
        card.word(at, 0x910C);
        card.word(at + 4, 0x31C);
        card.word(at + 8, 0x9104);
        card.word(at + 0x18, level);
    }

    int failed = 0;

    // As PCSX2 keeps a card: with the spare bytes after each page, and without.
    for (const bool spare : {true, false}) {
        const auto path = std::filesystem::temp_directory_path() / "deadrac_ps2_saves_test.ps2";
        {
            std::ofstream file(path, std::ios::binary);
            const std::vector<char> none(kSpare);

            for (std::size_t at = 0; at < card.clusters.size(); at += kPage) {
                file.write(reinterpret_cast<const char*>(card.clusters.data()) + at, kPage);

                if (spare) {
                    file.write(none.data(), kSpare);
                }
            }
        }

        const auto read = deadrac::program::read_ps2_saves(path);

        failed += check(read.error.empty(), "the card is read");
        failed += check(read.files.size() == 2, "both files are found");
        failed += check(read.saves.size() == 1, "the used slot, and only it, is listed");
        failed += check(!read.saves.empty() && read.saves[0].slot == 0, "it is slot 0");
        failed += check(
            !read.saves.empty() && read.saves[0].data.size() == 49080
                && read.saves[0].data[0x18] == 7,
            "its data is whole"
        );
        std::filesystem::remove(path);
    }

    failed += check_converter();

    std::puts(failed == 0 ? "ok" : "not ok");
    return failed == 0 ? 0 : 1;
}
