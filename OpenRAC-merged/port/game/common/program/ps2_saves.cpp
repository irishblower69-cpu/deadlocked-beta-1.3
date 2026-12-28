// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Reads this game's saves from PCSX2 memory cards (ps2_saves.h). The card's layout is documented
// (Ross Ridge, "PlayStation 2 Memory Card File System"): a superblock, a table of clusters in two
// levels, and folders of 512-byte entries. Every number read is checked: a damaged file gives an
// error, never a read outside it.

#include "program/ps2_saves.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <ctime>
#include <format>
#include <fstream>
#include <span>
#include <system_error>

namespace openrac::program {

namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

constexpr std::string_view kMagic = "Sony PS2 Memory Card Format ";
constexpr std::size_t kEntryBytes = 512;           // A folder entry, on a card and in a .psu.
constexpr std::size_t kSaveBytes = 49080;          // save<N>.bin of the game.
constexpr std::uint32_t kUsedCluster = 1u << 31;   // Set in the table for a cluster in use.
constexpr std::uint32_t kLastCluster = 0xFFFFFFFF;  // Ends a file's chain.
constexpr std::uint32_t kExists = 0x8000;
constexpr std::uint32_t kFolder = 0x20;
constexpr std::uintmax_t kMostBytes = 512u << 20;  // No card is bigger.

// A little-endian word of `data` at `at`, 0 past its end.
std::uint32_t word(std::span<const std::uint8_t> data, std::size_t at) {
    std::uint32_t value = 0;

    // A word that is not all inside reads as 0.
    if (at + sizeof value <= data.size()) {
        std::memcpy(&value, data.data() + at, sizeof value);
    }

    return value;
}

std::uint32_t half(std::span<const std::uint8_t> data, std::size_t at) {
    return word(data, at) & 0xFFFF;
}

// The file at `path`; empty when it cannot be read or is too big for a card.
Bytes read_file(const fs::path& path) {
    std::error_code error;
    const std::uintmax_t size = fs::file_size(path, error);

    if (error || size > kMostBytes) {
        return {};
    }

    Bytes data(static_cast<std::size_t>(size));
    std::ifstream file(path, std::ios::binary);

    // A short read gives what was read.
    if (!file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) {
        data.resize(static_cast<std::size_t>(std::max<std::streamsize>(file.gcount(), 0)));
    }

    return data;
}

// `t` in the player's time, "2026-12-27 20:15" by default; empty for no time.
std::string date_text(std::time_t t, const char* format = "%Y-%m-%d %H:%M") {
    if (t < 0) {
        return {};
    }

    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    std::array<char, 32> text{};

    std::strftime(text.data(), text.size(), format, &local);

    return text.data();
}

// One entry of a folder on a card or in a .psu.
struct Entry {
    std::uint32_t mode = 0;
    std::uint32_t length = 0;   // A file's bytes, a folder's entries.
    std::uint32_t cluster = 0;  // The first cluster of its data.
    std::string name;
    std::string date;  // When it was last written.
};

Entry read_entry(std::span<const std::uint8_t> raw) {
    Entry e;

    e.mode = half(raw, 0);
    e.length = word(raw, 4);
    e.cluster = word(raw, 0x10);
    const auto* name = reinterpret_cast<const char*>(raw.data() + 0x40);

    e.name.assign(name, std::find(name, name + 32, '\0'));
    const unsigned year = half(raw, 0x1E);

    // Written: a zero byte, seconds, minutes, hours, day, month, year, in Japan's time.
    if (year >= 2000 && year < 2200) {
        std::tm japan{};

        japan.tm_year = static_cast<int>(year) - 1900;
        japan.tm_mon = raw[0x1D] - 1;
        japan.tm_mday = raw[0x1C];
        japan.tm_hour = raw[0x1B] - 9;
        japan.tm_min = raw[0x1A];
        japan.tm_sec = raw[0x19];
#if defined(_WIN32)
        e.date = date_text(_mkgmtime(&japan));
#else
        e.date = date_text(timegm(&japan));
#endif
    }

    return e;
}

// A card file, read by its clusters.
class CardFile {
public:
    explicit CardFile(Bytes data) : m_data(std::move(data)) {
        m_page = half(m_data, 0x28);
        m_pages = half(m_data, 0x2A);
        m_clusters = word(m_data, 0x30);
        m_first = word(m_data, 0x34);
        m_root = word(m_data, 0x3C);
        const std::size_t card = m_page * m_pages * static_cast<std::size_t>(m_clusters);

        // Sizes no card has: nothing can be read.
        if (m_page < 512 || m_page > 4096 || m_pages == 0 || m_pages > 16 || m_clusters == 0
            || m_clusters > (1u << 20)) {
            m_page = 0;
            return;
        }

        // A file bigger than the card's data has the spare bytes after each page (16 for 512).
        m_stored = m_data.size() >= card + card / 32 ? m_page + m_page / 32 : m_page;
    }

    [[nodiscard]] bool valid() const { return m_page != 0; }

    // The entries of the folder whose data starts at `cluster`; its first entry counts them.
    std::vector<Entry> folder(std::uint32_t cluster) {
        const Bytes first = cluster_at(m_first + cluster);
        const std::uint32_t count = word(first, 4);

        // A folder's own entry comes first; more entries than a card can hold is damage.
        if (first.size() < kEntryBytes || count > 0x10000) {
            return {};
        }

        const Bytes raw = data(cluster, count * kEntryBytes);
        std::vector<Entry> entries;

        // Each whole entry read.
        for (std::size_t at = 0; at + kEntryBytes <= raw.size(); at += kEntryBytes) {
            entries.push_back(read_entry(std::span(raw).subspan(at, kEntryBytes)));
        }

        return entries;
    }

    std::vector<Entry> root() { return folder(m_root); }

    // `length` bytes of the chain that starts at `cluster`, fewer when the chain ends early.
    Bytes data(std::uint32_t cluster, std::size_t length) {
        Bytes out;

        // A chain is at most as long as the card, so a loop in a damaged one ends too.
        for (std::uint32_t n = 0; n < m_clusters && out.size() < length; ++n) {
            const Bytes piece = cluster_at(m_first + cluster);

            // Outside the file.
            if (piece.empty()) {
                break;
            }

            out.insert(out.end(), piece.begin(), piece.end());
            const std::uint32_t next = table(cluster);

            // The last cluster, or one the table calls free.
            if (next == kLastCluster || (next & kUsedCluster) == 0) {
                break;
            }

            cluster = next & ~kUsedCluster;
        }

        out.resize(std::min(out.size(), length));

        return out;
    }

private:
    [[nodiscard]] std::size_t cluster_bytes() const { return m_page * m_pages; }

    // The cluster `n` of the card without its spare bytes; empty outside the file.
    Bytes cluster_at(std::uint32_t n) {
        Bytes out;

        // Each page of the cluster.
        for (std::size_t p = 0; p < m_pages; ++p) {
            const std::size_t at = (static_cast<std::size_t>(n) * m_pages + p) * m_stored;

            if (at + m_page > m_data.size()) {
                return {};
            }

            const auto from = m_data.begin() + static_cast<std::ptrdiff_t>(at);
            out.insert(out.end(), from, from + static_cast<std::ptrdiff_t>(m_page));
        }

        return out;
    }

    // What the card's table says follows cluster `n`: its table is found through a table of
    // tables, whose clusters the superblock lists.
    std::uint32_t table(std::uint32_t n) {
        const auto each = static_cast<std::uint32_t>(cluster_bytes() / 4);
        const std::uint32_t outer = n / each / each;

        // The superblock lists 32.
        if (outer >= 32) {
            return kLastCluster;
        }

        const Bytes indirect = cluster_at(word(m_data, 0x50 + 4 * static_cast<std::size_t>(outer)));
        const Bytes table = cluster_at(word(indirect, static_cast<std::size_t>(n / each % each) * 4));

        return table.empty() ? kLastCluster : word(table, static_cast<std::size_t>(n % each) * 4);
    }

    Bytes m_data;
    std::size_t m_page = 0;         // A page's data bytes.
    std::size_t m_pages = 0;        // Pages in a cluster.
    std::size_t m_stored = 0;       // A page's bytes in the file.
    std::uint32_t m_clusters = 0;   // The card's clusters.
    std::uint32_t m_first = 0;      // Where files' clusters are counted from.
    std::uint32_t m_root = 0;       // The root folder's.
};

// What the player is told when a card has saves of a Ratchet game but not of this one.
std::string no_save_text(const std::vector<std::string>& folders) {
    // Any other version of the same game (Europe's, Japan's, the demo's).
    for (const std::string& name : folders) {
        for (const std::string_view other : {"BESCES-53285", "BISCPS-15099", "BISCPS-15100"}) {
            if (name.starts_with(other)) {
                return "This save is from another region's version. Only saves of the American "
                       "version (SCUS-97465) work here.";
            }
        }
    }

    return "There is no Ratchet: Deadlocked save (American version, SCUS-97465) in this file.";
}

// Puts one file of the save's folder in `card`, and in its saves when it is a used slot.
void add_file(Ps2Card& card, const std::string& name, const std::string& date, Bytes data) {
    // save0.bin to save9.bin are the slots.
    if (name.size() == 9 && name.starts_with("save") && name.ends_with(".bin")
        && name[4] >= '0' && name[4] <= '9' && used_save(data)) {
        card.saves.push_back({name[4] - '0', date, data});
    }

    card.files.emplace(name, std::move(data));
}

void read_card(Ps2Card& card, Bytes data) {
    CardFile file(std::move(data));

    if (!file.valid()) {
        card.error = "This memory card is damaged.";
        return;
    }

    std::vector<std::string> folders;

    // The save's folder, among the card's.
    for (const Entry& e : file.root()) {
        // Deleted entries stay on a card.
        if ((e.mode & kExists) == 0 || (e.mode & kFolder) == 0) {
            continue;
        }

        folders.push_back(e.name);

        if (e.name != kSaveFolder) {
            continue;
        }

        // Each file in it, whole.
        for (const Entry& f : file.folder(e.cluster)) {
            if ((f.mode & kExists) == 0 || (f.mode & kFolder) != 0 || f.length > (8u << 20)) {
                continue;
            }

            Bytes bytes = file.data(f.cluster, f.length);

            // A file cut short is damage: left out.
            if (bytes.size() == f.length) {
                add_file(card, f.name, f.date, std::move(bytes));
            }
        }
    }

    if (card.files.empty()) {
        card.error = no_save_text(folders);
    }
}

void read_psu(Ps2Card& card, const Bytes& data) {
    const std::span<const std::uint8_t> all(data);
    const Entry folder = read_entry(all.first(kEntryBytes));

    if (folder.name != kSaveFolder) {
        card.error = no_save_text({folder.name});
        return;
    }

    std::size_t at = kEntryBytes;

    // Its entries, each file's data after it, filled up to 1024 bytes.
    for (std::uint32_t n = 0; n < folder.length && at + kEntryBytes <= all.size(); ++n) {
        const Entry f = read_entry(all.subspan(at, kEntryBytes));

        at += kEntryBytes;

        if ((f.mode & kFolder) != 0) {
            continue;
        }

        if (f.length > all.size() - at) {
            break;
        }

        const auto bytes = all.subspan(at, f.length);

        add_file(card, f.name, f.date, Bytes(bytes.begin(), bytes.end()));
        at += (static_cast<std::size_t>(f.length) + 1023) / 1024 * 1024;

        if (at > all.size()) {
            break;
        }
    }
}

// When the file was last written, in the player's time.
std::string written(const fs::path& path) {
    std::error_code error;
    const auto when = fs::last_write_time(path, error);

    if (error) {
        return {};
    }

    return date_text(std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now()
        + std::chrono::duration_cast<std::chrono::system_clock::duration>(
            when - fs::file_time_type::clock::now()
        )
    ));
}

// A card kept as a folder: its saves' folder is `folder`.
void read_folder(Ps2Card& card, const fs::path& folder) {
    std::error_code error;

    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        if (it->is_regular_file(error)) {
            add_file(
                card, it->path().filename().string(), written(it->path()), read_file(it->path())
            );
        }
    }
}

// Writes `data` to `path` through a file beside it, so that a failure leaves what was there.
bool write_file(const fs::path& path, const Bytes& data) {
    fs::path part = path;
    part += ".new";
    std::error_code error;

    {
        std::ofstream file(part, std::ios::binary | std::ios::trunc);
        file.write(
            reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size())
        );
        file.close();

        if (!file) {
            fs::remove(part, error);
            return false;
        }
    }

    fs::rename(part, path, error);

    return !error;
}

}  // namespace

bool used_save(const std::vector<std::uint8_t>& data) {
    // The file's size, the header every slot has, and the level saved: -1 in a slot never used.
    return data.size() == kSaveBytes && word(data, 0) == 0x910C && word(data, 4) == 0x31C
           && word(data, 8) == 0x9104 && word(data, 0x18) != 0xFFFFFFFF;
}

bool slot_used(const std::filesystem::path& cards, int slot) {
    return used_save(read_file(cards / kSaveFolder / std::format("save{}.bin", slot)));
}

Ps2Card read_ps2_saves(const std::filesystem::path& path) {
    Ps2Card card;
    std::error_code error;
    const fs::path folder = path.parent_path();

    if (folder.filename() == kSaveFolder) {
        read_folder(card, folder);
    } else if (fs::is_directory(folder / kSaveFolder, error)
               && path.filename() == "_pcsx2_superblock") {
        read_folder(card, folder / kSaveFolder);
    } else {
        Bytes data = read_file(path);
        const std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());

        if (text.starts_with(kMagic)) {
            read_card(card, std::move(data));
        } else if (data.size() >= (8u << 20) && word(data, 0) == 0xFFFFFFFF) {
            card.error = "This memory card is empty: it was never formatted.";
        } else if (used_save(data)) {
            // One slot's file by itself; its name says which, the first when it does not.
            const std::string name = path.filename().string();
            const bool named = name.size() == 9 && name.starts_with("save") && name[4] >= '0'
                               && name[4] <= '9' && name.ends_with(".bin");

            add_file(card, named ? name : "save0.bin", written(path), std::move(data));
        } else if (data.size() >= kEntryBytes * 3 && (word(data, 0) & 0xFFFF & kFolder) != 0
                   && (word(data, 0) & kExists) != 0) {
            read_psu(card, data);
        } else {
            card.error = "This is not a PCSX2 memory card (.ps2) or save export (.psu).";
        }
    }

    std::ranges::sort(card.saves, {}, &Ps2Save::slot);

    // The game's files are there, but nothing was saved.
    if (card.error.empty() && card.saves.empty()) {
        card.error = "Ratchet: Deadlocked is on this memory card, but all its slots are empty.";
    }

    return card;
}

std::string load_ps2_save(
    const std::filesystem::path& cards,
    const Ps2Card& card,
    const Ps2Save& save,
    int slot,
    std::filesystem::path& backup
) {
    std::error_code error;
    backup.clear();

    // The player's saves are copied first, to where back-up-saves.cmd keeps its copies.
    if (fs::exists(cards / kSaveFolder, error)) {
        const fs::path to = fs::absolute(cards).lexically_normal().parent_path() / "saves-backup"
                            / date_text(std::time(nullptr), "%Y-%m-%d_%H%M%S");

        fs::create_directories(to, error);

        if (!error) {
            fs::copy(cards, to, fs::copy_options::recursive | fs::copy_options::skip_existing, error);
        }

        // Without the copy nothing is changed.
        if (error) {
            return "Your saves could not be backed up, so nothing was changed.";
        }

        backup = to;
    }

    const fs::path folder = cards / kSaveFolder;

    fs::create_directories(folder, error);

    // A new card also needs the other files the game keeps there, the empty slots with them.
    for (const auto& [name, data] : card.files) {
        // A name from the card is only ever a file in this folder.
        if (name.empty() || name.find_first_of("/\\:") != std::string::npos || name.front() == '.'
            || (name.starts_with("save") && used_save(data)) || fs::exists(folder / name, error)) {
            continue;
        }

        if (!write_file(folder / name, data)) {
            return "The save could not be written.";
        }
    }

    if (!write_file(folder / std::format("save{}.bin", slot), save.data)) {
        return "The save could not be written.";
    }

    return {};
}

}  // namespace openrac::program
