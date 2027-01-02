// SPDX-License-Identifier: GPL-3.0-or-later
//
// Code mods as single .dll files (dll_mods.h). A mod's library is not added to the crash handler's
// own images (runtime::add_own_library): that handler ends the program at once, before the
// __except below could turn the mod off.

#include "dll_mods.h"

#include <algorithm>
#include <cstring>
#include <deque>
#include <format>
#include <fstream>
#include <map>
#include <system_error>
#include <type_traits>
#include <vector>

#include "common/log.h"
#include "rac4/mod_api.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace deadrac::dll_mods {

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): dll_mods.h
bool g_any = false;

#if defined(_WIN32)
namespace {

struct Mod {
    void (*changed)(bool on) = nullptr;  // a switch of the program's own (add_switch)
    HMODULE library = nullptr;
    std::string name;
    std::string file;   // its file's name: what the switches are remembered by
    std::string group;  // its switch's heading
    void (*on_unload)() = nullptr;
    void (*on_toggle)(int) = nullptr;
    void (*on_value)(int) = nullptr;
    std::string value_name;  // its slider's; empty for none
    int value = 0, minimum = 0, maximum = 0, step = 1;
    bool on = true;
    bool crashed = false;
};

struct Hook {
    Mod* mod;
    Rac4HookCallback callback;
    void* user_data;
};

// The functions of Rac4HostApi carry no state, so it is kept here. Game thread only.
Game g_game;
std::deque<Mod> g_mods;  // a deque: Hook keeps pointers into it
std::vector<Hook> g_hooks[RAC4_HOOK_COUNT];
Mod* g_loading = nullptr;
int g_level = -1;  // the last level told
std::filesystem::path g_switches;  // the file that remembers them

// The remembered switches: a line each, "1 file.dll" for on and "0 file.dll" for off.
std::map<std::string, bool> read_switches() {
    std::map<std::string, bool> out;
    std::ifstream in(g_switches);

    for (std::string line; std::getline(in, line);) {
        if (line.size() > 2 && (line[0] == '0' || line[0] == '1') && line[1] == ' ') {
            out[line.substr(2)] = line[0] == '1';
        }
    }
    return out;
}

// Writes them, keeping those of mods that are not in the folder now.
void write_switches() {
    std::map<std::string, bool> all = read_switches();

    for (const Mod& mod : g_mods) {
        // A crash is not the player's choice.
        if (!mod.crashed) {
            all[mod.file] = mod.on;
        }
    }
    std::ofstream out(g_switches, std::ios::trunc);

    for (const auto& [file, on] : all) {
        out << (on ? "1 " : "0 ") << file << '\n';
    }
    if (!out) {
        log::warn("the mods' switches cannot be written to {}", g_switches.string());
    }
}

// Where the sliders stand: a line each, "150 file.dll", in values.txt beside the switches.
std::map<std::string, int> read_values() {
    std::map<std::string, int> out;
    std::ifstream in(g_switches.parent_path() / "values.txt");
    int value = 0;

    for (std::string file; in >> value && std::getline(in >> std::ws, file);) {
        out[file] = value;
    }
    return out;
}

void write_values() {
    std::map<std::string, int> all = read_values();

    for (const Mod& mod : g_mods) {
        if (!mod.value_name.empty()) {
            all[mod.file] = mod.value;
        }
    }
    std::ofstream out(g_switches.parent_path() / "values.txt", std::ios::trunc);

    for (const auto& [file, value] : all) {
        out << value << ' ' << file << '\n';
    }
    if (!out) {
        log::warn("the mods' sliders cannot be remembered in {}", g_switches.parent_path().string());
    }
}

void crashed(Mod& mod, DWORD code) {
    mod.crashed = true;
    log::error("mod {} crashed (code 0x{:08X}) and is off until the game starts again", mod.name, code);
}

// Copies between two places of this program that may be bad pointers of a mod's: false then.
bool copy(void* to, const void* from, std::size_t size) {
    SIZE_T done = 0;

    return ReadProcessMemory(GetCurrentProcess(), from, to, size, &done) != 0 && done == size;
}

// A mod's text, at most 1000 characters; a bad pointer gives what could be read.
std::string text_of(const char* text) {
    std::string out;

    while (text != nullptr && out.size() < 1000) {
        char part[128];
        // Not past the end of a page, so that a text just before unreadable memory is read whole.
        const std::size_t size =
            std::min(sizeof part, 0x1000 - (reinterpret_cast<std::uintptr_t>(text) & 0xFFF));

        if (!copy(part, text, size)) {
            break;
        }
        const std::size_t length = strnlen(part, size);

        out.append(part, length);
        if (length < size) {
            break;
        }
        text += size;
    }
    return out;
}

void host_log_info(const char* mod_name, const char* msg) {
    log::info("mod {}: {}", text_of(mod_name), text_of(msg));
}

int host_register_hook(Rac4HookId hook, Rac4HookCallback cb, void* user_data) {
    const int id = static_cast<int>(hook);

    if (g_loading == nullptr || cb == nullptr || id < 0 || id >= RAC4_HOOK_COUNT) {
        return 0;
    }
    g_hooks[id].push_back({g_loading, cb, user_data});
    return 1;
}

void* host_get_symbol(const char* name) {
    const std::string text = text_of(name);

    return text.empty() || g_game.function == nullptr ? nullptr : g_game.function(text.c_str());
}

void* host_guest_to_host(std::uint32_t ps2_addr, std::size_t access_size) {
    const std::size_t at = ps2_addr & 0x1FFFFFFFu;

    // The scratchpad (0x70000000) is not main memory: masked, it lies past the end.
    if (g_game.ram == nullptr || access_size == 0 || at >= g_game.ram_size
        || access_size > g_game.ram_size - at) {
        return nullptr;
    }
    return g_game.ram + at;
}

int host_read_guest(std::uint32_t ps2_addr, void* out_buf, std::size_t size) {
    const void* from = host_guest_to_host(ps2_addr, size);

    return from != nullptr && copy(out_buf, from, size) ? 1 : 0;
}

int host_write_guest(std::uint32_t ps2_addr, const void* in_buf, std::size_t size) {
    void* to = host_guest_to_host(ps2_addr, size);

    return to != nullptr && copy(to, in_buf, size) ? 1 : 0;
}

int host_loaded_level() {
    return g_game.loaded_level != nullptr ? g_game.loaded_level() : -1;
}

constexpr Rac4HostApi kApi = {
    RAC4_MOD_ABI_VERSION,
    host_log_info,
    host_register_hook,
    host_get_symbol,
    host_guest_to_host,
    host_read_guest,
    host_write_guest,
    host_loaded_level,
};

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"  // __try

// Everything a mod raises is its own to answer for, but a stack overflow: the guard page is gone.
int filter(DWORD code) {
    return code == EXCEPTION_STACK_OVERFLOW ? EXCEPTION_CONTINUE_SEARCH : EXCEPTION_EXECUTE_HANDLER;
}

// The calls into a mod: 0, or the code of the exception it raised. Kept free of C++ objects,
// which __try does not allow, and never inlined into a function that has some.
[[gnu::noinline]] DWORD call_init(
    Rac4ModInitFn init, const Rac4HostApi* api, const Rac4ModInfo** info
) {
    __try {
        *info = init(api);
    } __except (filter(GetExceptionCode())) {
        return GetExceptionCode();
    }
    return 0;
}

[[gnu::noinline]] DWORD call_hook(Rac4HookCallback callback, void* event, void* user_data) {
    __try {
        callback(event, user_data);
    } __except (filter(GetExceptionCode())) {
        return GetExceptionCode();
    }
    return 0;
}

[[gnu::noinline]] DWORD call_unload(void (*on_unload)()) {
    __try {
        on_unload();
    } __except (filter(GetExceptionCode())) {
        return GetExceptionCode();
    }
    return 0;
}

[[gnu::noinline]] DWORD call_toggle(void (*on_toggle)(int), int on) {
    __try {
        on_toggle(on);
    } __except (filter(GetExceptionCode())) {
        return GetExceptionCode();
    }
    return 0;
}

#pragma clang diagnostic pop

// Runs the mods of one hook, in the order they asked. Each gets a copy of `event` of its own.
template <typename Event>
void run(Rac4HookId id, const Event* event) {
    for (const Hook& hook : g_hooks[id]) {
        if (!hook.mod->on || hook.mod->crashed) {
            continue;
        }
        DWORD code = 0;

        if constexpr (std::is_void_v<Event>) {
            code = call_hook(hook.callback, nullptr, hook.user_data);
        } else {
            Event own = *event;

            code = call_hook(hook.callback, &own, hook.user_data);
        }
        if (code != 0) {
            crashed(*hook.mod, code);
        }
    }
}

// Loads one library into `mod`. Returns why not, empty when loaded.
std::string load_one(const std::filesystem::path& path, Mod& mod) {
    // A file that is no Windows library fails with an error to log, not with a box that waits for a click.
    DWORD old_mode = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &old_mode);
    mod.library = LoadLibraryExW(
        path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS
    );
    const DWORD load_error = GetLastError();
    SetThreadErrorMode(old_mode, nullptr);
    SetLastError(load_error);
    if (mod.library == nullptr) {
        const DWORD error = GetLastError();

        return std::format(
            "Windows cannot open it (error {}{})",
            error,
            error == ERROR_BAD_EXE_FORMAT ? ": not a 64-bit .dll" : ""
        );
    }
    const auto init =
        reinterpret_cast<Rac4ModInitFn>(GetProcAddress(mod.library, "rac4_mod_init"));

    if (init == nullptr) {
        return "it does not export rac4_mod_init";
    }
    const Rac4ModInfo* given = nullptr;
    Rac4ModInfo info{};

    g_loading = &mod;
    const DWORD code = call_init(init, &kApi, &given);

    g_loading = nullptr;
    if (code != 0) {
        return std::format("it crashed as it started (code 0x{:08X})", code);
    }
    if (given == nullptr) {
        return "it refused to load";
    }
    // The version first: another version's struct may be shorter.
    if (!copy(&info.abi_version, given, sizeof info.abi_version)) {
        return "its Rac4ModInfo cannot be read";
    }
    if (info.abi_version < 1 || info.abi_version > RAC4_MOD_ABI_VERSION) {
        return std::format(
            "it was made for version {} of mod_api.h, this game has up to {}",
            info.abi_version,
            RAC4_MOD_ABI_VERSION
        );
    }
    // Version 1's struct ended before `group`, version 2's before `value_name`.
    if (!copy(
            &info,
            given,
            info.abi_version == 1   ? offsetof(Rac4ModInfo, group)
            : info.abi_version == 2 ? offsetof(Rac4ModInfo, value_name)
                                    : sizeof info
        )) {
        return "its Rac4ModInfo cannot be read";
    }
    if (const std::string name = text_of(info.name); !name.empty()) {
        mod.name = name;
    }
    mod.on_unload = info.on_unload;
    mod.on_toggle = info.on_toggle;
    mod.group = text_of(info.group);
    mod.on = info.abi_version == 1 || info.starts_on != 0;
    // A slider with a range that makes sense.
    if (info.on_value != nullptr && info.value_min < info.value_max && info.value_step > 0) {
        mod.value_name = text_of(info.value_name);
        mod.on_value = info.on_value;
        mod.minimum = info.value_min;
        mod.maximum = info.value_max;
        mod.step = info.value_step;
        mod.value = std::clamp(info.value_start, info.value_min, info.value_max);
    }
    log::info("mod {} {} loaded", mod.name, text_of(info.version));
    return {};
}

}  // namespace

std::string load(const std::filesystem::path& folder, const Game& game) {
    std::vector<std::filesystem::path> files;
    std::error_code error;

    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end;
         it.increment(error)) {
        std::error_code ignored;

        if (_wcsicmp(it->path().extension().c_str(), L".dll") == 0
            && it->is_regular_file(ignored)) {
            files.push_back(std::filesystem::absolute(it->path(), ignored));
        }
    }
    std::sort(files.begin(), files.end());
    g_game = game;
    g_switches = folder / "on-off.txt";
    const std::map<std::string, bool> remembered = read_switches();
    int refused = 0;

    for (const std::filesystem::path& path : files) {
        Mod& mod = g_mods.emplace_back();
        const std::u8string file = path.filename().u8string();

        mod.file.assign(file.begin(), file.end());
        mod.name = mod.file;
        const std::string why = load_one(path, mod);

        if (why.empty()) {
            if (const auto it = remembered.find(mod.file); it != remembered.end()) {
                mod.on = it->second;
            }
            // Its slider where the player left it, told to the mod now.
            if (!mod.value_name.empty()) {
                const std::map<std::string, int> values = read_values();

                if (const auto at = values.find(mod.file); at != values.end()) {
                    mod.value = std::clamp(at->second, mod.minimum, mod.maximum);
                }
                if (const DWORD code = call_toggle(mod.on_value, mod.value); code != 0) {
                    crashed(mod, code);
                }
            }
            // A mod with a slider changes something by it: told how its switch stands too.
            if (!mod.value_name.empty() && mod.on_toggle != nullptr && !mod.crashed) {
                if (const DWORD code = call_toggle(mod.on_toggle, mod.on ? 1 : 0); code != 0) {
                    crashed(mod, code);
                }
            }
            continue;
        }
        ++refused;
        log::warn("mod {} not loaded: {}", mod.name, why);
        // What it registered before it failed goes with it.
        for (std::vector<Hook>& hooks : g_hooks) {
            std::erase_if(hooks, [&mod](const Hook& hook) { return hook.mod == &mod; });
        }
        if (mod.library != nullptr) {
            FreeLibrary(mod.library);
        }
        g_mods.pop_back();
    }
    g_any = !g_mods.empty();
    return refused == 0 ? std::format("{} loaded", g_mods.size())
                        : std::format("{} loaded, {} not", g_mods.size(), refused);
}

std::vector<Switch> switches() {
    std::vector<Switch> out;

    for (const Mod& mod : g_mods) {
        out.push_back(
            {mod.name, mod.group, mod.on && !mod.crashed, mod.crashed, mod.value_name, mod.value,
             mod.minimum, mod.maximum, mod.step}
        );
    }
    return out;
}

void add_switch(
    const std::string& key, const std::string& name, bool on, void (*changed)(bool on)
) {
    const std::map<std::string, bool> remembered = read_switches();
    const auto found = remembered.find(key);
    Mod& mod = g_mods.emplace_back();

    mod.file = key;
    mod.name = name;
    mod.on = found != remembered.end() ? found->second : on;
    mod.changed = changed;
    g_any = true;
    changed(mod.on);
}

void set_on(std::size_t index, bool on) {
    if (index >= g_mods.size() || g_mods[index].on == on || g_mods[index].crashed) {
        return;
    }
    Mod& mod = g_mods[index];

    mod.on = on;
    log::info("mod {} turned {}", mod.name, on ? "on" : "off");
    write_switches();
    if (mod.changed != nullptr) {
        mod.changed(on);
    }
    if (mod.on_toggle != nullptr) {
        if (const DWORD code = call_toggle(mod.on_toggle, on ? 1 : 0); code != 0) {
            crashed(mod, code);
        }
    }
}

void set_value(std::size_t index, int value) {
    if (index >= g_mods.size()) {
        return;
    }
    Mod& mod = g_mods[index];

    if (mod.crashed || mod.value_name.empty() || value < mod.minimum || value > mod.maximum
        || value == mod.value) {
        return;
    }
    mod.value = value;
    write_values();
    if (const DWORD code = call_toggle(mod.on_value, value); code != 0) {
        crashed(mod, code);
    }
}

void unload() {
    if (g_any && g_game.sync != nullptr) {
        g_game.sync();
    }
    for (auto it = g_mods.rbegin(); it != g_mods.rend(); ++it) {
        if (it->on_unload == nullptr || it->crashed) {
            continue;
        }
        if (const DWORD code = call_unload(it->on_unload); code != 0) {
            log::error("mod {} crashed as the game closed (code 0x{:08X})", it->name, code);
        }
    }
    g_any = false;
}

void run_frame_start() {
    run<void>(RAC4_HOOK_FRAME_START, nullptr);
}

void run_frame_end() {
    if (g_game.sync != nullptr) {
        g_game.sync();
    }
    const int level = host_loaded_level();

    if (level != g_level) {
        const Rac4LevelEvent event{level, g_level};

        g_level = level;
        if (level >= 0) {
            run(RAC4_HOOK_LEVEL_LOAD, &event);
        }
    }
    const std::uint32_t player = g_game.player != nullptr ? g_game.player() : 0;

    if (player != 0 && !g_hooks[RAC4_HOOK_PLAYER_TICK].empty()) {
        // The player's block: his place at +0xA0, his health at +0x2E20.
        Rac4PlayerEvent event{level, player, {}, 0.0f};

        if (host_read_guest(player + 0xA0u, event.position, sizeof event.position) != 0
            && host_read_guest(player + 0x2E20u, &event.health, sizeof event.health) != 0) {
            run(RAC4_HOOK_PLAYER_TICK, &event);
        }
    }
    run<void>(RAC4_HOOK_FRAME_END, nullptr);
}

#else

std::string load(const std::filesystem::path&, const Game&) {
    return "none (.dll mods are for Windows)";
}
std::vector<Switch> switches() {
    return {};
}
// No remembered switches here: the program's own switch keeps its default.
void add_switch(const std::string&, const std::string&, bool on, void (*changed)(bool on)) {
    if (changed != nullptr) {
        changed(on);
    }
}
void set_on(std::size_t, bool) {}
void set_value(std::size_t, int) {}
void unload() {}
void run_frame_start() {}
void run_frame_end() {}

#endif

}  // namespace deadrac::dll_mods
