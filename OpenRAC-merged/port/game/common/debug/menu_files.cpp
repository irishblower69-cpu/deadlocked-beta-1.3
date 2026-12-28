// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The menu's Storage tab: a row for each folder OpenRAC keeps the player's files in
// (program/file_places.h), this game's first and then the ones every game shares, with the
// launcher's colour for it and how many files it holds. A press opens the folder in the system's
// file manager (the Files app on Android); when nothing can open it, its path is copied instead
// and a notification says where it is. This is the only place in the game that opens a folder.
// Above them, saves of a PCSX2 memory card are found and put in a slot (program/ps2_saves.h).
// Nothing is removed here: the game is running, and the launcher removes nothing meanwhile either.

#include <chrono>
#include <filesystem>
#include <format>
#include <imgui.h>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <SDL3/SDL.h>

#include "common/env.h"
#include "common/log.h"
#include "debug/menu_ui.h"
#include "debug/overlay.h"
#include "platform/show_folder.h"
#include "program/file_places.h"
#include "program/program.h"
#include "program/ps2_saves.h"

namespace openrac::frontend::debug_overlay {

namespace {

// One row of the Storage tab: the place, its path as text and how many files it holds.
struct FileRow {
    program::FilePlace place;  // The folder, its title and its help text.
    std::string path;          // UTF-8, whatever the player's name
    std::string count;         // "12 files", "Empty"
    bool empty = false;        // It holds no file.
};

// A place's colour, as the launcher's Storage tile has it (StorageBlock.svelte COLORS).
struct PlaceColor {
    std::string_view id;  // FilePlace::id
    ImU32 color;          // the square before the row's name
};

constexpr PlaceColor kColors[] = {
    {.id = "saves", .color = IM_COL32(0xd9, 0xa0, 0x5b, 0xff)},
    {.id = "texture-packs", .color = IM_COL32(0xb9, 0x71, 0x6b, 0xff)},
    {.id = "overrides", .color = IM_COL32(0xb9, 0x71, 0x6b, 0xff)},
    {.id = "mods", .color = IM_COL32(0x9c, 0x82, 0xb5, 0xff)},
    {.id = "mod-files", .color = IM_COL32(0x9c, 0x82, 0xb5, 0xff)},
    {.id = "exports", .color = IM_COL32(0xa5, 0x9a, 0x7f, 0xff)},
    {.id = "logs", .color = IM_COL32(0x7d, 0x74, 0x68, 0xff)},
    {.id = "screenshots", .color = IM_COL32(0x6f, 0x9c, 0x97, 0xff)},
    {.id = "settings", .color = IM_COL32(0x8e, 0x76, 0x55, 0xff)},
    {.id = "controls", .color = IM_COL32(0xc9, 0x8a, 0x4b, 0xff)},
    {.id = "recordings", .color = IM_COL32(0x7d, 0x94, 0x66, 0xff)},
};

// Returns the colour of the place `id`; a place with none gets the launcher's grey.
ImU32 color_of(std::string_view id) {
    // The first entry with this id.
    for (const PlaceColor& c : kColors) {
        if (c.id == id) {
            return c.color;
        }
    }

    return IM_COL32(0x5d, 0x58, 0x52, 0xff);
}

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): the Storage tab's free functions
// carry no state pointer; only the window thread touches these (11.4)

// The rows the tab shows, read again by refresh().
std::vector<FileRow> g_rows;

// The rows are read on the first frame: -10 s is long before any ImGui time.
double g_read_at = -10.0;  // ImGui's time the rows were last read

// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// Returns `path` as UTF-8 text.
std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();

    return std::string(text.begin(), text.end());
}

// Returns how many files `folder` holds, as the row shows it: "Empty", "1 file", up to "1000+ files".
std::string count_of(const std::filesystem::path& folder) {
    std::error_code e;
    int files = 0;

    // Counting stops at the end of the folder or at a read error, which leaves the count so far.
    for (std::filesystem::directory_iterator it(folder, e), end; !e && it != end; it.increment(e)) {
        ++files;

        // Past 999 the row says "1000+", so the rest of a big folder is not read.
        if (files > 999) {
            break;
        }
    }

    // A folder that is missing or cannot be read shows as empty too.
    if (files == 0) {
        return "Empty";
    }

    // Past the limit the row gives no exact number; one file is a singular.
    return files > 999 ? std::string("1000+ files")
                       : std::format("{} {}", files, files == 1 ? "file" : "files");
}

// The places again, at most once a second: a screenshot taken meanwhile shows in its count.
void refresh() {
    const double now = ImGui::GetTime();

    // Rows read less than a second ago are fresh enough.
    if (now - g_read_at < 1.0 && !g_rows.empty()) {
        return;
    }

    g_read_at = now;
    g_rows.clear();

    // One row a place, in the order file_places() gives them.
    for (program::FilePlace& place : program::file_places()) {
        FileRow row{.place = {}, .path = utf8(place.folder), .count = count_of(place.folder)};

        row.empty = row.count == "Empty";

        // As the launcher: a contributor's folder shows with the developer tools only, and one
        // the player rarely fills shows once it holds a file.
        if ((place.contributor || (place.when_used && row.empty)) && !s.developer) {
            continue;
        }

        row.place = std::move(place);
        g_rows.push_back(std::move(row));
    }
}

// Opens the row's folder in the file manager, made first if it is missing; else copies its path and
// says so.
void open(const FileRow& row) {
    std::error_code ignored;

    std::filesystem::create_directories(row.place.folder, ignored);

    // The file manager has it, so no notification is needed.
    if (platform::show_folder(row.place.folder)) {
        return;
    }

    // Nothing could open it: the path goes to the clipboard and a warning stays up 8 seconds.
    const bool copied = SDL_SetClipboardText(row.path.c_str());

    notify({
        .id = "files.open",
        .title = "This folder cannot be opened here",
        .text = row.path,
        .where = copied ? "Its path is copied" : std::string(),
        .tone = Tone::Warning,
        .seconds = 8.0,
    });
}

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): as the rows above

// The file the player picked, left by the system's file window, which may answer on a thread of its
// own; taken by the panel.
std::mutex g_picked_mutex;
std::optional<std::string> g_picked;

// The card read last, the file's name for the player and the slot its saves go to.
program::Ps2Card g_card;
std::string g_card_name;
int g_to_slot = 0;
int g_sure = -1;  // The save whose press must be repeated, as its slot is in use; -1 for none.

// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// Keeps the file the player picked for the panel; none when they closed the window.
void SDLCALL picked_file(void* /*user*/, const char* const* files, int /*filter*/) {
    if (files != nullptr && files[0] != nullptr) {
        const std::lock_guard lock(g_picked_mutex);
        g_picked = files[0];
    }
}

// Opens the system's file window on PCSX2's memory cards when they are where it keeps them.
void pick_card() {
    static constexpr SDL_DialogFileFilter kFilters[] = {
        {"PCSX2 memory cards and saves", "ps2;psu;bin"}, {"All files", "*"}
    };
    std::string from;

    // PCSX2's own folder, in the player's documents.
    if (const char* documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)) {
        std::error_code error;
        const std::u8string name(documents, documents + std::string_view(documents).size());
        std::filesystem::path cards = std::filesystem::path(name) / "PCSX2" / "memcards";

        if (std::filesystem::is_directory(cards, error)) {
            from = utf8(cards.make_preferred()) + "\\";
        }
    }

    SDL_ShowOpenFileDialog(
        picked_file,
        nullptr,
        SDL_GetKeyboardFocus(),
        kFilters,
        2,
        from.empty() ? nullptr : from.c_str(),
        false
    );
}

// Reads the card the player picked, if they did since the last frame.
void take_picked() {
    std::optional<std::string> picked;

    {
        const std::lock_guard lock(g_picked_mutex);
        picked.swap(g_picked);
    }

    // For checks without the system's file window: the file named is read once.
    static bool asked = false;

    if (!asked) {
        asked = true;

        if (const std::optional<std::filesystem::path> given = env::path(env::Var::Ps2Save)) {
            picked = utf8(*given);
        }
    }

    if (!picked) {
        return;
    }

    const std::filesystem::path path(std::u8string(picked->begin(), picked->end()));

    g_card = program::read_ps2_saves(path);
    g_card_name = utf8(path.filename());
    g_sure = -1;

    // The first empty slot is offered, else the first.
    g_to_slot = 0;
    for (int slot = 0; slot < program::kSaveSlots; ++slot) {
        if (!program::slot_used(program::g_options.cards, slot)) {
            g_to_slot = slot;
            break;
        }
    }

    log::info(
        "PCSX2 saves: {} used slot(s) in {}{}{}",
        g_card.saves.size(),
        g_card_name,
        g_card.error.empty() ? "" : ": ",
        g_card.error
    );
}

// Puts save `n` of the card in the slot chosen, and says how it went.
void load_save(std::size_t n) {
    std::filesystem::path backup;
    const program::Ps2Save& save = g_card.saves[n];
    const std::string error =
        program::load_ps2_save(program::g_options.cards, g_card, save, g_to_slot, backup);

    g_sure = -1;
    g_read_at = -10.0;
    log::info(
        "PCSX2 saves: slot {} of {} to slot {}: {}; the saves before are in {}",
        save.slot + 1,
        g_card_name,
        g_to_slot + 1,
        error.empty() ? "done" : error,
        utf8(backup)
    );
    notify({
        .id = "files.ps2",
        .title = error.empty() ? std::format("The save is in slot {}", g_to_slot + 1)
                               : std::string("The save was not loaded"),
        .text = error.empty() ? std::string("Choose Load Game in the game's menu to play it.")
                              : error,
        .where = backup.empty() ? std::string() : "Your saves before: " + utf8(backup),
        .tone = error.empty() ? Tone::Done : Tone::Warning,
        .seconds = 10.0,
    });
}

// The rows that load a save of a PCSX2 memory card.
void ps2_saves_rows(int entry, const char* section) {
    take_picked();
    menu_heading("PCSX2 save files");

    if (menu_row("Load a PCSX2 save file...")) {
        pick_card();
    }

    note_hover_row(
        entry,
        section,
        "Load a PCSX2 save file",
        "Pick a PCSX2 memory card (.ps2) or a save export (.psu) with an American Ratchet: "
        "Deadlocked save. For a card PCSX2 keeps as a folder, pick any file in it. The card itself "
        "is not changed, and your saves here are copied to saves-backup first."
    );

    // No card read yet, or nothing on it to load.
    if (g_card_name.empty()) {
        return;
    }

    if (!g_card.error.empty()) {
        menu_note(g_card_name.c_str());
        menu_note(g_card.error.c_str());
        return;
    }

    const std::filesystem::path& cards = program::g_options.cards;
    const bool in_use = program::slot_used(cards, g_to_slot);
    const int moved = menu_choice(
        "Put it in", std::format("Slot {} ({})", g_to_slot + 1, in_use ? "in use" : "empty")
    );

    if (moved != 0) {
        g_to_slot = (g_to_slot + moved + program::kSaveSlots) % program::kSaveSlots;
        g_sure = -1;
    }

    note_hover_row(entry, section, "Put it in", "The slot of the game's Load menu the save goes to.");

    // One row a used slot of the card.
    for (std::size_t n = 0; n < g_card.saves.size(); ++n) {
        const program::Ps2Save& save = g_card.saves[n];
        const bool ask = g_sure == static_cast<int>(n);
        const std::string label = ask ? std::format("Press again to replace slot {}", g_to_slot + 1)
                                      : std::format("Load slot {} of {}", save.slot + 1, g_card_name);
        const std::string id = std::format("ps2-save-{}", save.slot);
        const bool pressed = menu_row(
            label.c_str(),
            ask ? ui().gold : ui().text,
            [&](ImDrawList* list, ImVec2 right) {
                const ImVec2 size = ImGui::CalcTextSize(save.date.c_str());
                list->AddText(
                    ImVec2(right.x - size.x, right.y - size.y * 0.5f), ui().dim, save.date.c_str()
                );
            },
            0.0f,
            id.c_str()
        );

        note_hover_row(entry, section, label, "Copies this save into the slot chosen above.");

        // A slot in use takes a second press.
        if (pressed && in_use && !ask) {
            g_sure = static_cast<int>(n);
        } else if (pressed) {
            load_save(n);
        }
    }
}

}  // namespace

void file_places_panel() {
    refresh();
    const int entry = static_cast<int>(menu::Id::FilePlaces);
    const char* section = menu::entry(menu::Id::FilePlaces).section;

    // First, so that nobody has to scroll for it.
    ps2_saves_rows(entry, section);
    menu_heading("Folders");

    bool shared = false;  // The shared places' heading is drawn.

    // One row a place, its file count drawn at the right, centred on the row's middle.
    for (const FileRow& row : g_rows) {
        // The first shared place starts their group, as in the launcher's Storage tile.
        if (row.place.shared && !shared) {
            shared = true;
            menu_heading("Shared by all games");
        }

        // The launcher's square before the name: filled, or a ring for a folder with no file.
        const RowExtra extra{
            .icon = [&row](ImDrawList* list, ImVec2 a, float size) {
                const float side = size * 0.5f;
                const ImVec2 from(a.x + (size - side) * 0.5f, a.y + (size - side) * 0.5f);
                const ImVec2 to(from.x + side, from.y + side);
                const ImU32 color = color_of(row.place.id);

                // An empty folder: the colour as a ring, as in the launcher.
                if (row.empty) {
                    list->AddRect(from, to, color, side * 0.25f, 0, side * 0.17f);
                } else {
                    list->AddRectFilled(from, to, color, side * 0.25f);
                }
            },
        };
        const bool pressed = menu_row(
            row.place.title.c_str(),
            ui().text,
            [&](ImDrawList* list, ImVec2 right) {
                const ImVec2 size = ImGui::CalcTextSize(row.count.c_str());
                list->AddText(
                    ImVec2(right.x - size.x, right.y - size.y * 0.5f), ui().dim, row.count.c_str()
                );
            },
            0.0f,
            row.place.id.c_str(),
            &extra
        );
        note_hover_row(entry, section, row.place.title, row.place.help + "\n\n" + row.path);

        // A press opens the folder.
        if (pressed) {
            open(row);
        }
    }
}

}  // namespace openrac::frontend::debug_overlay
