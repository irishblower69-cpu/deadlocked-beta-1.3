// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// deadrac-<game>: one of the games, native. Every game's program is this
// file and those of program/, linked with that game's translated C and its description
// (deadrac_game, generated from port/game/<id>/hostgen.json).
//
//   deadrac-<id> --data <install>/active/<game>/data [--cards DIR] [--frames N] [--stop-on-missing]
//                [--level N] [--skip-movies] [--mods DIR] [--settings FILE] [--plugins FILE]
//                [--probes DIR] [--no-mods]
//
// The data folder is what the extractor made from the player's disc
// (tools/extractor.py; the launcher's "Set up from your disc"). The program
// does what the console's loader and the game's start-up code did, then runs
// the game's own main, translated from its decompilation:
//
//   1. game memory, laid out as the console's (port/runtime);
//   2. the executable's data copied to its addresses, from the player's copy
//      of it (its code bytes come along and are never run);
//   3. the game's functions registered by code address, with the level
//      program that is loaded deciding which ones a level address means;
//   4. the game's main.
//
// A function that has no C yet (still assembly in the decompilation, or a
// library not replaced yet) is logged and returns, and the game carries on;
// --stop-on-missing stops at the first one instead and says which, for checks.
//
// This file is the program's start: the command line read, the session's log opened, the
// executable loaded, the window and the sound opened, the mods loaded, the game's main run. The
// rest is in program/: options (the command line and default paths), vsync (each frame's end),
// sound, movie, levels (the level programs, --check-levels) and game_host (game_host.h's host
// side), with program.h for what they share.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "assets/disc/sector_map.h"
#include "common/build_info.h"
#include "common/cache_folder.h"
#include "common/crash.h"
#include "common/env.h"
#include "common/log.h"
#include "common/profiler.h"
#include "common/stats.h"
#include "common/system_info.h"
#include "dll_mods.h"
#include "mods.h"
#include "deadrac/test_menu_host.h"
#include "deadrac/ee.h"
#include "deadrac/elf.h"
#include "deadrac/game_host.h"
#include "deadrac/guest.h"
#include "deadrac/memory.h"
#include "deadrac/sound_engine.h"
#include "program/interface_runs.h"
#include "program/program.h"

#ifdef OPENRAC_FRONTEND
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_misc.h>

#include "built_in_mods.h"
#include "debug_overlay.h"
#ifdef OPENRAC_VOICE
#include "debug/voice.h"
#endif
#include "enhanced/renderer/fur.h"
#include "enhanced/viewer/probe_lighting.h"
#include "frontend.h"
#include "frontend/mod_media.h"
#include "game/common/profile.h"
#include "mod_menu.h"
#include "options_menu.h"
#include "deadrac/coop.h"
#include "program/coop.h"
#include "platform/bindings.h"
#include "platform/input.h"
#include "platform/launcher_session.h"
#include "platform/pump.h"
#include "platform/window.h"
#include "renderer/gl/gl.h"
#include "renderer/textures/pack_pictures.h"
#include "renderer/textures/pcsx2_pack.h"
#include "renderer/textures/texture_pack.h"
#include "scene/moby_pose.h"
#include "settings.h"
#endif
#if defined(OPENRAC_IOS)
#include "platform/ios.h"
#endif
#if defined(OPENRAC_ANDROID_ACTIVITY) || defined(OPENRAC_IOS)
// The game as Android's activity loads it (libdeadrac-<id>.so): main is SDL_main, which SDL's
// activity calls with the arguments the launcher gave it. The executable beside it
// (libdeadrac-<id>-cli.so) keeps its main.
#include <SDL3/SDL_main.h>
#endif

#ifdef OPENRAC_FRONTEND
#include <stb_image.h>
#include <stb_image_write.h>

namespace {
// A texture pack's PNGs (renderer/textures/texture_pack.h), read and written with stb.
template <bool GsAlpha>
std::optional<deadrac::renderer::Rgba8Image> texture_pack_load(const std::filesystem::path& file) {
    int w = 0;
    int h = 0;
    int channels = 0;
#if defined(_WIN32)
    std::FILE* input = nullptr;

    _wfopen_s(&input, file.c_str(), L"rb");
#else
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): stb reads a C FILE*, closed 11 lines down
    std::FILE* input = std::fopen(file.c_str(), "rb");
#endif
    // A file that cannot be opened has no picture.
    if (input == nullptr) {
        return std::nullopt;
    }

    // stb is asked for 4 channels, RGBA, whatever the file holds.
    unsigned char* pixels = stbi_load_from_file(input, &w, &h, &channels, 4);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the C FILE* stb read, opened 11 lines up
    std::fclose(input);

    // stb could not read the file as a picture.
    if (pixels == nullptr) {
        return std::nullopt;
    }

    deadrac::renderer::Rgba8Image image(w, h);

    // Four bytes a pixel, RGBA.
    std::copy(pixels, pixels + static_cast<std::ptrdiff_t>(w) * h * 4, image.pixels.begin());
    stbi_image_free(pixels);

    // PCSX2 packs keep the GS's alpha scale, where 0x80 is opaque (assumed).
    if constexpr (GsAlpha) {
        // Grey and RGB files carry no alpha, so stb wrote 255; the GS's opaque replaces it.
        if (channels == 1 || channels == 3) {
            // Alpha is the fourth byte of each pixel.
            for (std::size_t a = 3; a < image.pixels.size(); a += 4) {
                image.pixels[a] = 0x80;
            }
        }
    }

    return image;
}

// Writes `image` to `file` as a PNG, 4 bytes a pixel. False when stb cannot write it.
bool texture_pack_save(
    const std::filesystem::path& file, const deadrac::renderer::Rgba8Image& image
) {
    return stbi_write_png(
               file.string().c_str(),
               image.width,
               image.height,
               4,
               image.pixels.data(),
               image.width * 4
           )
           != 0;
}

// A level's planet name for the dump's folders (renderer/textures/texture_pack.h): the game's own
// table, and the port's own worlds (frontend/world.cpp): the title screen's (99) and the flights
// between planets (98, Going Commando's 95 to 97 and Up Your Arsenal's 92 to 97).
std::string texture_pack_level_name(int level) {
    constexpr int kTitleWorld = 99;
    constexpr int kFirstFlightWorld = 92;

    // The title screen is a port world the game's table does not know.
    if (level == kTitleWorld) {
        return "Title screen";
    }

    const char* name = deadrac_game_has_level(level) ? deadrac_game_level_name(level) : nullptr;

    // Levels 92 to 98 with no name in the game's table are the port's flights between planets.
    if (name == nullptr && level >= kFirstFlightWorld && level < kTitleWorld) {
        return "Flights";
    }

    return name != nullptr ? name : "";
}

// A texture pack's animated GIF (renderer/textures/texture_pack.h): its frames and their delays,
// looped.
std::optional<deadrac::renderer::texture_pack::Animation> texture_pack_load_gif(
    const std::filesystem::path& file
) {
    std::ifstream in(file, std::ios::binary);

    const std::vector<char> bytes{
        std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()
    };
    int* delays = nullptr;
    int w = 0;
    int h = 0;
    int frames = 0;
    int channels = 0;

    unsigned char* pixels = stbi_load_gif_from_memory(
        reinterpret_cast<const stbi_uc*>(bytes.data()),
        static_cast<int>(bytes.size()),
        &delays,
        &w,
        &h,
        &frames,
        &channels,
        4
    );

    // Not a GIF stb can read.
    if (pixels == nullptr) {
        return std::nullopt;
    }

    deadrac::renderer::texture_pack::Animation animation;
    const auto frame_bytes = static_cast<std::ptrdiff_t>(w) * h * 4;
    // A delay this short or none is drawn at 10 a second, as browsers do.
    constexpr int kShortestDelayMs = 20;
    constexpr int kUsualDelayMs = 100;
    constexpr std::uint32_t kMicrosecondsPerMs = 1000;

    // stb gives all frames in one buffer; each is cut out with its own delay.
    for (int i = 0; i < frames; ++i) {
        deadrac::renderer::Rgba8Image image(w, h);

        std::copy(pixels + i * frame_bytes, pixels + (i + 1) * frame_bytes, image.pixels.begin());
        animation.frames.push_back(std::move(image));
        const int delay = delays != nullptr ? delays[i] : 0;

        animation.durations_us.push_back(
            static_cast<std::uint32_t>(delay < kShortestDelayMs ? kUsualDelayMs : delay)
            * kMicrosecondsPerMs
        );
    }

    stbi_image_free(pixels);
    stbi_image_free(delays);

    return animation;
}
}  // namespace

extern "C" unsigned char* deadrac_game_load_png(const char* path, int* width, int* height) {
#if defined(_WIN32)
    std::FILE* input = nullptr;

    _wfopen_s(&input, std::filesystem::path(reinterpret_cast<const char8_t*>(path)).c_str(), L"rb");
#else
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): stb reads a C FILE*, closed 12 lines down
    std::FILE* input = std::fopen(path, "rb");
#endif
    // A file that cannot be opened has no picture.
    if (input == nullptr) {
        return nullptr;
    }

    int channels = 0;
    // stb is asked for 4 channels, RGBA, whatever the file holds.
    // NOLINTNEXTLINE(misc-const-correctness): it is returned as the C API's unsigned char*
    unsigned char* pixels = stbi_load_from_file(input, width, height, &channels, 4);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): the C FILE* stb read, opened 12 lines up
    std::fclose(input);

    return pixels;
}

extern "C" void deadrac_game_free_png(unsigned char* pixels) {
    stbi_image_free(pixels);
}
#else
extern "C" unsigned char* deadrac_game_load_png(const char*, int*, int*) {
    return nullptr;
}

extern "C" void deadrac_game_free_png(unsigned char*) {}
#endif

namespace {
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): the game's C callbacks carry no state pointer (11.4)

// Mount strings live for the session; C callbacks never retain a temporary filesystem string.
std::vector<std::string> g_destination_mounts;
std::string g_campaign_mount;

// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)
}  // namespace

extern "C" {
const char* deadrac_game_disc_files = nullptr;
const char* deadrac_game_card_dir = nullptr;
const char* deadrac_game_mods_dir = nullptr;
const struct deadrac_map_config* deadrac_game_map = nullptr;
const struct deadrac_map_config* deadrac_game_destinations = nullptr;
unsigned deadrac_game_destination_count = 0;
int deadrac_game_active_destination = -1;
unsigned deadrac_game_mods_generation = 0;
const deadrac_test_menu_game* deadrac_game_test_menu = nullptr;

void deadrac_game_select_destination(int index) {
    // An index the registry does not hold is a caller's bug, so the program stops.
    if (index < -1 || index >= static_cast<int>(deadrac_game_destination_count)) {
        deadrac_game_crash("An invalid destination index reached the resource selector");
    }

    // A destination reads its own map and mount; the campaign (-1) reads the campaign's mount.
    deadrac_game_active_destination = index;
    deadrac_game_map = index >= 0 ? &deadrac_game_destinations[index] : nullptr;
    const char* mods_dir = g_campaign_mount.empty() ? nullptr : g_campaign_mount.c_str();

    // A destination's own mount over the campaign's.
    if (index >= 0) {
        mods_dir = g_destination_mounts[index].c_str();
    }

    deadrac_game_mods_dir = mods_dir;

    ++deadrac_game_mods_generation;
}

const char* deadrac_game_destination_dir(int index) {
    return index >= 0 && static_cast<std::size_t>(index) < g_destination_mounts.size()
               ? g_destination_mounts[index].c_str()
               : nullptr;
}

struct deadrac_online_session deadrac_online{};
int deadrac_game_language = 1;
int deadrac_game_no_card = 0;
int deadrac_game_start_level = -1;
int deadrac_game_direct_start = 0;
void (*deadrac_game_on_frame)(unsigned frame) = nullptr;
int (*deadrac_game_bolts)(void) = nullptr;
int (*deadrac_game_presence)(char* out, int size) = nullptr;
uint32_t (*deadrac_game_player)(void) = nullptr;
float deadrac_game_camera_times = 1.0f;
int (*deadrac_game_two_players)(void) = nullptr;
int (*deadrac_game_skip_buttons)(void) = nullptr;
void (*deadrac_game_skip)(void) = nullptr;
int (*deadrac_game_flight)(void) = nullptr;
int (*deadrac_game_loading_draws_world)(void) = nullptr;
int (*deadrac_game_mode)(uint32_t* mode) = nullptr;
int (*deadrac_game_touch)(const char** context, const char* hints[OPENRAC_TOUCH_HINTS_MAX]) =
    nullptr;
int (*deadrac_game_hero_position)(float xyz[3]) = nullptr;
int (*deadrac_game_camera_position)(float xyz[3]) = nullptr;
int (*deadrac_game_updating_moby)(deadrac_game_moby* out) = nullptr;
int (*deadrac_game_hero)(float position[3], float rotation[3], int32_t* state) = nullptr;
int (*deadrac_game_camera_turn)(uint8_t, float, float*, float[3], unsigned*) = nullptr;
int (*deadrac_game_moby_uv_scroll)(uint32_t, int16_t[2]) = nullptr;
float deadrac_game_camera_speed = 1.0f;
float deadrac_game_tick_stretch = 1.0f;
const deadrac_front_end* deadrac_game_front_end = nullptr;
const deadrac_game_play* deadrac_game_play_host = nullptr;
const deadrac_game_tools* deadrac_game_tools_host = nullptr;

// The hook points of this disc's build, for mods (hostgen's hooks.c; mods.h's HookPoint is its
// layout).
// NOLINTBEGIN(readability-identifier-naming): hostgen's hooks.c defines these C symbols by name
extern const deadrac::mods::HookPoint deadrac_game_hook_points[];
extern const int deadrac_game_hook_point_count;
// NOLINTEND(readability-identifier-naming)
}

// The menu's typefaces (cmake/Games.cmake, deadrac_menu_fonts), also used for texture packs' SVG
// text.
// NOLINTBEGIN(readability-identifier-naming): cmake/Games.cmake generates these symbols by name
extern const unsigned char deadrac_font_inter[];
extern const unsigned int deadrac_font_inter_size;
extern const unsigned char deadrac_font_orbitron[];
extern const unsigned int deadrac_font_orbitron_size;

// NOLINTEND(readability-identifier-naming)

namespace {

namespace fs = std::filesystem;
using namespace deadrac;
using namespace deadrac::program;

}  // namespace

namespace deadrac::program {

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): the program's free functions carry no state pointer (11.4)

Options g_options;
long g_frame = 0;
gaddr g_chain = 0;
bool g_vsync_since_kick = true;
PictureLists g_picture_lists;
bool g_window = false;
std::chrono::steady_clock::time_point g_next_frame;
unsigned g_draws = 0;
bool g_reports_draws = false;

// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

}  // namespace deadrac::program

namespace {

// The moby being updated, asked by the report itself (common/crash.h, set_moby_source).
bool updating_moby(crash::Moby& out) {
    deadrac_game_moby m{};

    // No moby is being updated, or this game cannot tell, so the report names none.
    if (deadrac_game_updating_moby == nullptr || deadrac_game_updating_moby(&m) == 0) {
        return false;
    }

    out.address = m.address;
    out.oclass = m.oclass;

    // The three coordinates: x, y, z.
    for (int i = 0; i < 3; ++i) {
        out.position[i] = m.position[i];
    }

    out.has_uid = m.uid >= 0;
    out.uid = m.uid;

    return true;
}

// The log's level for the session header: debug, verbose, or info with how to get more.
const char* log_level_name() {
    // Debug and below say only their name.
    if (log::level() <= log::Level::Debug) {
        return "debug";
    }

    return log::level() <= log::Level::Verbose
               ? "verbose"
               : "info (OPENRAC_LOG=verbose, or verbose_log = 1 in the settings, for more)";
}

// This run's log (common/log.h: the earlier runs' moved along) and its header; crash reports go
// to <data>/crashes (common/crash.h). OPENRAC_LOG_FILE names the log file instead (begun afresh,
// nothing moved along) and OPENRAC_CRASH_DIR the crash reports' folder, so a play-test keeps both
// in its own folder.
void open_session(int argc, char** argv) {
    const long offset = crash::local_offset();
    // Room for crash::format_time's date, time and offset.
    char started[40];
    crash::format_time(static_cast<long long>(std::time(nullptr)), offset, started, sizeof(started));
    const std::optional<std::filesystem::path> log_file = env::path(env::Var::LogFile);
    const bool own_file = log_file && !log_file->empty();
    const bool opened = own_file ? log::open_session_file(*log_file)
                                 : log::open_session(g_options.data, program_name(), 5);
    if (!opened) {
        log::warn(
            "the log cannot be written in {}",
            own_file ? log_file->string() : g_options.data.string()
    );
    }
    const std::optional<std::filesystem::path> crash_dir = env::path(env::Var::CrashDir);
    crash::configure(
        crash_dir && !crash_dir->empty() ? *crash_dir : g_options.data / "crashes",
        program_name(),
        started
    );
#ifdef OPENRAC_FRONTEND
    frontend::debug_overlay::set_picker_report_folder(g_options.data.string());
#endif
    crash::set_moby_source(updating_moby);
    // The header names the log level and, below debug, how to get more.
    const char* level = log_level_name();

    log::header("==== OpenRAC session ====");
    // As a C string: libc++ formats a whole char array, past its NUL.
    log::header(std::format("session   {}", static_cast<const char*>(started)));
    log::header(
        std::format("deadrac   {}, commit {}", build_info::version(), build_info::commit())
    );
    log::header(
        std::format(
            "game      {}: {}, disc {}", deadrac_game.id, deadrac_game.title, deadrac_game.serial
        )
    );
    log::header(
        std::format("system    {}, {} of memory", system_info::os(), system_info::memory())
    );
    log::header(std::format("cpu       {}", system_info::cpu()));
    log::header(std::format("command   {}", command_line(argc, argv)));
    log::header(std::format("log       {}", level));
    log::header("=========================");
}

// The keyboard and mouse as a mod reads them (deadrac_mod.h's deadrac_input), from the frontend's
// state for the tick about to run; null without a window.
const deadrac_input* mod_input() {
#ifdef OPENRAC_FRONTEND
    // Without a window there is no keyboard or mouse to read.
    if (g_window) {
        const frontend::KeyboardMouseView view = frontend::keyboard_mouse();
        const auto* km = static_cast<const platform::KeyboardMouse*>(view.state);

        // No keyboard state yet means no input for mods.
        if (km != nullptr) {
            static deadrac_input in{};

            in.size = sizeof in;
            in.tick = km->tick;
            static_assert(sizeof in.keys == platform::kKeyCount);
            std::memcpy(in.keys, km->keys.data(), sizeof in.keys);
            in.mouse_held = km->mouse_held;
            in.mouse_pressed = km->mouse_pressed;
            in.mouse_dx = km->mouse_dx;
            in.mouse_dy = km->mouse_dy;
            in.wheel_x = km->wheel_x;
            in.wheel_y = km->wheel_y;
            in.focused = km->focused ? 1 : 0;
            in.captured = km->captured ? 1 : 0;
            frontend::mouse_motion(&in.mouse_dx, &in.mouse_dy, &in.captured);  // _RECORD, _REPLAY
            in.overlay = view.overlay ? 1 : 0;
            in.pointer_x = view.pointer_x;
            in.pointer_y = view.pointer_y;
            in.pointer_inside = view.pointer_inside ? 1 : 0;
            return &in;
        }
    }
#endif

    return nullptr;
}

#ifdef OPENRAC_FRONTEND
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): the mods' C callbacks carry no state pointer (11.4)

// What mods loaded before the window asked of its keyboard and cursor (load_mods).
bool g_early_keyboard = false;
std::optional<bool> g_early_capture;

// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

// Gives the window what the mods loaded before it asked for.
void apply_early_mod_input() {
    // A mod that took the keyboard before the window opened gets it now.
    if (g_early_keyboard) {
        frontend::take_keyboard();
    }

    // A mod that asked to capture or free the cursor early has that done now.
    if (g_early_capture) {
        frontend::capture_mouse(*g_early_capture);
    }
}
#endif

// The .dll mods' switches (dll_mods.h) in the menu's Mods tab: item N + 1 is mod N.
constexpr std::uint32_t kSliders = 1000;

void show_dll_mods() {
    std::vector<mods::DeveloperMenuItem> items;
    std::uint32_t action = 1;

    for (const dll_mods::Switch& mod : dll_mods::switches()) {
        mods::DeveloperMenuItem item;

        item.label = mod.name;
        item.group = mod.group;
        item.action = action;
        item.kind = mods::MenuItemKind::Switch;
        item.value = mod.on ? 1 : 0;
        items.push_back(item);

        // Its slider right under it: item kSliders + N + 1 is mod N's.
        if (!mod.value_name.empty()) {
            item.label = mod.value_name;
            item.action += kSliders;
            item.kind = mods::MenuItemKind::Slider;
            item.value = mod.value;
            item.minimum = mod.minimum;
            item.maximum = mod.maximum;
            item.step = mod.step;
            items.push_back(std::move(item));
        }
        ++action;
    }
    // A group's switches together, the groups by name; each keeps its action, so its mod.
    std::stable_sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
        return a.group < b.group;
    });

    if (!items.empty()) {
        mods::set_program_menu("Mods", std::move(items));
    }
}

// Each tick: the menu's switches to the mods, and a mod that crashed to its switch, locked.
void sync_dll_mods() {
    const std::vector<dll_mods::Switch> switches = dll_mods::switches();

    for (std::size_t i = 0; i < switches.size(); ++i) {
        mods::DeveloperMenuItem* item =
            mods::program_menu_item(static_cast<std::uint32_t>(i) + 1);

        if (item == nullptr) {
            continue;
        }
        if (!switches[i].crashed) {
            dll_mods::set_on(i, item->value != 0);
            if (const mods::DeveloperMenuItem* slider =
                    mods::program_menu_item(kSliders + static_cast<std::uint32_t>(i) + 1)) {
                dll_mods::set_value(i, slider->value);
            }
        } else if (!item->locked) {
            item->label += " (crashed)";
            item->value = 0;
            item->locked = true;
        }
    }
}

// The native mods the launcher's list has on (mods.h, docs/port/MODS.md), bound to this disc's hook
// points (hostgen's hooks.c), once the game's functions are registered and before it runs; the
// session header says which loaded.
// NOLINTNEXTLINE(readability-function-size): load_mods holds rac1's branch and moby offsets (joint_frame); that logic is P3-02's
void load_mods() {
    mods::Host host;

    host.game = deadrac_game.game;
    host.version = game_version();
    host.deadrac_version = build_info::version();
    host.hooks = deadrac_game_hook_points;
    host.hook_count = deadrac_game_hook_point_count;
    host.list = g_options.plugins;
    host.stack = g_options.mods.empty() ? std::filesystem::path() : g_options.mods / "stack.json";
    host.purist = g_options.no_mods;

    // The --mods mount also works without a plugin list or stack.json (loose replacements).
    if (g_options.custom_map) {
        host.overrides.emplace_back(g_options.custom_map->id, g_options.custom_map->name);
    } else if (!g_options.mods.empty()) {
        // Online play shows this name in the notice that asks the player to turn it off.
        const bool edited = std::filesystem::exists(g_options.mods / "packed.json");
        const std::string folder = edited ? "Edited levels" : g_options.mods.filename().string();
        host.overrides.emplace_back("game-data", folder.empty() ? "Game data overrides" : folder);
    }
    for (const auto& map : g_options.destinations) {
        host.overrides.emplace_back(map.id, map.name);
    }
    host.loaded_level = deadrac_game_loaded_overlay;
    host.pad_hook = &deadrac_game_pad_report_hook;
    host.scripts = deadrac_game_script_binding();  // generated (sdk/tools/gen_binding.py), or none
    host.input = mod_input;
    host.play = deadrac_game_play_host;
    host.cards = deadrac_game_card_dir != nullptr ? deadrac_game_card_dir : "memcard";
    host.mod_data = g_options.mod_data;
    host.data = g_options.data;
    host.games_root = g_options.games_root;
    // Mods ask for the active destination's mods folder, which changes with the destination.
    host.pack_folder = [] {
        return deadrac_game_mods_dir;
    };
#ifdef OPENRAC_FRONTEND
    // The mods' own sounds (interface 1.12), on the window's sound output.
    host.sound_load = frontend::mod_sound_load;
    host.sound_play = frontend::mod_sound_play;
    host.sound_set = frontend::mod_sound_set;
    host.sound_stop = frontend::mod_sound_stop;
    // The mods' motor values (interface 1.37), played with the game's by the window's input.
    host.motors = [](const void* mod, int port, bool small_motor, std::uint8_t large_motor) {
        // Without a window there is no pad to rumble.
        if (g_window) {
            frontend::set_mod_motors(mod, port, small_motor, large_motor);
        }
    };
    host.drop_motors = [](const void* mod) {
        // Without a window there is no pad to stop.
        if (g_window) {
            frontend::drop_mod_motors(mod);
        }
    };
    host.language = frontend::options_menu::language;
    // Turns a mod's joint offsets for one moby into the scene's joint modifiers.
    host.joint_offsets = [](std::uint32_t moby, const deadrac_joint_offset* joints, int count) {
        std::vector<assets::rac1::JointModifier> mods;
        mods.reserve(static_cast<std::size_t>(count));

        // Each offset becomes one modifier.
        for (int i = 0; i < count; ++i) {
            assets::rac1::JointModifier m;
            const bool set = (joints[i].joint & mods::kJointPoseSet) != 0;

            // The joint number fits a byte once the set flag is masked off.
            m.joint = static_cast<std::uint8_t>(
                std::min<std::uint32_t>(joints[i].joint & ~mods::kJointPoseSet, 0xFF)
            );
            // Composed with the pose (q * rotation, translation added), or the pose set: the game's
            // blend toward the modifier, at weight 1.
            m.mode = set ? 1 : 0;
            m.weight = set ? 1.0f : 0.0f;

            // The rotation is a quaternion, four floats.
            for (int k = 0; k < 4; ++k) {
                m.quat[k] = joints[i].rotation[k];
            }

            // The model's units to the skeleton's packed ones (1/1024).
            for (int k = 0; k < 3; ++k) {
                m.trans[k] = joints[i].translation[k] * 1024.0f;
            }

            mods.push_back(m);
        }

        scene::set_extra_joint_modifiers(moby, std::move(mods));
    };

    // Ratchet & Clank's moby: its place at +0x10, its scale at +0x2C and its turn's rows at +0xC0;
    // the pose's translations are in 1/1024 of the model's units.
    if (std::string_view(deadrac_game.game) == "rac1") {
        host.joint_frame = [](std::uint32_t moby, int joint, float* out) -> int {
            const auto& memory = runtime::Memory::get();
            const std::span<const std::uint8_t> ram(memory.base(), memory.ram_size());

            // The moby's record, the 0x100 bytes read here, must lie inside RAM.
            if (moby == 0 || joint < 0 || moby > ram.size() || ram.size() - moby < 0x100) {
                return 0;
            }

            const auto pose = scene::moby_pose_matrices(ram, moby);

            // A joint the pose does not have gives no frame.
            if (static_cast<std::size_t>(joint) >= pose.size()) {
                return 0;
            }

            // Reads a float of the moby's record at offset `at`.
            const auto f32 = [&](std::uint32_t at) {
                float v = 0.0f;
                std::memcpy(&v, ram.data() + moby + at, 4);
                return v;
            };
            const float scale = f32(0x2C);
            const auto& f = pose[static_cast<std::size_t>(joint)];

            // The axes (no place, no 1/1024), then the place; each a sum of the moby's turn's rows.
            for (int a = 0; a < 4; ++a) {
                // The place row also leaves the pose's 1/1024 units.
                const float unit = a < 3 ? scale : scale / 1024.0f;

                // One value each for x, y and z.
                for (int k = 0; k < 3; ++k) {
                    // The axes start from nothing; the place starts at the moby's own place.
                    float v = a < 3 ? 0.0f : f32(0x10 + 4u * static_cast<std::uint32_t>(k));

                    // A sum over the moby's three turn rows.
                    for (int r = 0; r < 3; ++r) {
                        v += f[static_cast<std::size_t>(a)][r] * unit
                             * f32(
                                 0xC0 + 0x10u * static_cast<std::uint32_t>(r)
                                 + 4u * static_cast<std::uint32_t>(k)
                             );
                    }

                    // A broken pose gives the mod no frame rather than a NaN.
                    if (!std::isfinite(v)) {
                        return 0;
                    }

                    out[3 * a + k] = v;
                }
            }

            return 1;
        };
    }
#endif
    // Mods set a music group's volume through this.
    host.music_gain = [](int group, float gain) {
        deadrac_sound_set_stream_gain(group, gain);
    };
    // A mod's savestate takes the program's frame state through this, beside the game's memory.
    host.capture_savestate_runtime = [](mods::SavestateRuntime* state) {
        // With nowhere to write, nothing is captured.
        if (state == nullptr) {
            return false;
        }

        state->frame = static_cast<std::uint64_t>(program::g_frame);
        state->display_chain = program::g_chain;
        state->draws = program::g_draws;
        state->reports_draws = program::g_reports_draws;
        state->vsync_since_kick = program::g_vsync_since_kick;
        state->overlay = deadrac_game_loaded_overlay();
        return true;
    };
    // A mod's savestate load puts the program's frame state back and stops the old state's sounds.
    host.restore_savestate_runtime = [](const mods::SavestateRuntime* state) {
        // With no state given, the program stays as it is.
        if (state == nullptr) {
            return;
        }

        program::g_frame = static_cast<long>(state->frame);
        program::g_chain = state->display_chain;
        program::g_draws = state->draws;
        program::g_reports_draws = state->reports_draws;
        program::g_vsync_since_kick = state->vsync_since_kick;
        program::g_next_frame = {};
        deadrac_guest_set_overlay(state->overlay);
        deadrac_game_restore_overlay(state->overlay);
        deadrac_sound_stop_all();
        deadrac_stream_stop(0);
#ifdef OPENRAC_FRONTEND
        frontend::savestate_restored(state->frame);
#endif
    };
    host.savestate_extra_size = deadrac_game_snapshot_extra_size;
    host.savestate_extra_save = deadrac_game_snapshot_extra_save;
    host.savestate_extra_load = deadrac_game_snapshot_extra_load;
#ifdef OPENRAC_FRONTEND
    host.since_control = []() -> std::int64_t {
        return program::g_window ? frontend::since_control() : -1;
    };
#endif
    host.prepare_cold_savestate = [](int overlay) {
        deadrac_game_clear_level_programs();

        // Overlay -1 means no level program was loaded when the state was saved.
        if (overlay >= 0) {
            deadrac_guest_prepare_level_program(overlay);
            deadrac_guest_restore_level_program(overlay);
        }
    };
#ifdef OPENRAC_FRONTEND
    // The mods built into the program (built_in_mods.h): Ratchet & Clank's keyboard and mouse,
    // with its settings from the settings file.
    host.built_ins = mods::built_in_mods();
    host.built_in_settings["keyboard-mouse"] = settings::get().keyboard_mouse;
    host.built_in_write =
        [](const std::string& id, const std::string& key, const std::string& text) {
            // Only the keyboard-and-mouse mod keeps its settings in the settings file.
            if (id == "keyboard-mouse") {
                settings::get().keyboard_mouse[key] = text;
                settings::save();
            }
        };
    host.built_in_reread = [](std::map<std::string, std::map<std::string, std::string>>& out) {
        // A settings file that cannot be read again leaves the mod's settings as they are.
        if (!settings::reread_keyboard_mouse()) {
            return false;
        }

        out["keyboard-mouse"] = settings::get().keyboard_mouse;
        return true;
    };
    // Mods loaded before the window opens (a mod that makes the Vulkan device): what they ask of
    // the keyboard and the cursor is kept for the window (apply_early_mod_input).
    host.take_input = [](std::uint32_t devices) {
        // A mod may take the keyboard from the game's own controls.
        if ((devices & OPENRAC_INPUT_KEYBOARD) != 0) {
            // Before the window opens, the request waits for apply_early_mod_input.
            if (g_window) {
                frontend::take_keyboard();
            } else {
                g_early_keyboard = true;
            }
        }
    };
    host.capture_mouse = [](bool capture) {
        // Before the window opens, the request waits for apply_early_mod_input.
        if (g_window) {
            frontend::capture_mouse(capture);
        } else {
            g_early_capture = capture;
        }
    };
    host.graphics = frontend::mod_graphics;
    host.menu_rect = frontend::mod_menu::rect;
    host.menu_text = frontend::mod_menu::text_at;
    // Mods open links and copy text through SDL.
    host.open_url = [](const char* url) {
        return SDL_OpenURL(url);
    };
    host.set_clipboard = [](const char* text) {
        return SDL_SetClipboardText(text);
    };
    host.set_views = frontend::set_view_source;
    // A mod that makes the Vulkan device hands its setup to the window through this.
    host.set_vulkan_setup = [](const deadrac_vulkan_setup* setup) {
        platform::VulkanSetup s;

        // A null setup clears the mod's setup, so the window makes its own device.
        if (setup != nullptr) {
            s = {setup->user, setup->create_instance, setup->physical_device, setup->create_device};
        }

        platform::set_vulkan_setup(s);
    };
#endif
    // "2026-10-21 14:02:11 +0200" as "2026-10-21T14:02:11+02:00".
    char when[40];

    crash::format_time(
        static_cast<long long>(std::time(nullptr)), crash::local_offset(), when, sizeof(when)
    );
    std::string now = when;

    // format_time's form is 25 characters; any other form is passed on as it is.
    if (now.size() == 25) {
        now = now.substr(0, 10) + "T" + now.substr(11, 8) + now.substr(20, 3) + ":"
              + now.substr(23, 2);
    }

    host.now = now;
    log::header(std::format("mods      {}", mods::load(host)));
    // Mods unload at exit, after the game's main has returned.
    std::atexit([] { mods::unload(); });

    // The menu's background picture lies in the .dll mods' folder.
    for (const char* name : {"menu-background.png", "menu-background.jpg"}) {
        std::error_code error;

        // The first one there is it.
        if (!g_options.dll_mods.empty() && fs::is_regular_file(g_options.dll_mods / name, error)) {
            frontend::debug_overlay::menu_background(g_options.dll_mods / name);
            break;
        }
    }

    // The single-file .dll mods, off with --no-mods as every other.
    if (!g_options.dll_mods.empty() && !g_options.no_mods) {
        dll_mods::Game game;

        game.ram = deadrac_guest_base;
        game.ram_size = deadrac_guest_ram_size;
        game.loaded_level = deadrac_game_loaded_overlay;
        // Asked each tick: the game's program sets it after the mods load.
        game.player = [] {
            return deadrac_game_player != nullptr ? deadrac_game_player() : std::uint32_t{0};
        };
        game.function = [](const char* name) {
            // The function sandbox (game-tests) calls the game by address, in the loaded level.
            const std::string_view asked(name);
            if (asked == "deadrac_guest_call_regs") {
                return reinterpret_cast<void*>(deadrac_guest_call_regs);
            }
            if (asked == "deadrac_guest_function_name") {
                return reinterpret_cast<void*>(deadrac_guest_function_name);
            }
            // For mods that call the game (docs/glue): the loaded level's address of level 0's data,
            // and room on the game's stack for the points that a game function takes.
            if (asked == "deadrac_relocate_level_data") {
                return reinterpret_cast<void*>(deadrac_relocate_level_data);
            }
            if (asked == "deadrac_guest_stack_take") {
                return reinterpret_cast<void*>(+[](std::uint32_t size, std::uint32_t* before) {
                    *before = deadrac_guest_sp;
                    return deadrac_guest_frame(size);
                });
            }
            if (asked == "deadrac_guest_stack_give_back") {
                return reinterpret_cast<void*>(+[](std::uint32_t before) { deadrac_guest_sp = before; });
            }
            // For the camera distance mod: how many times as far the camera stays from the player.
            if (asked == "deadrac_camera_distance") {
                return reinterpret_cast<void*>(+[](float times) {
                    deadrac_game_camera_times = times >= 0.25f && times <= 4.0f ? times : 1.0f;
                });
            }
            // For Mod Studio's bridge (mods_src/studio_bridge.c): reads the level's models, textures and
            // sounds again, from the --mods folder `folder` when it gives one.
            if (asked == "deadrac_reload_mods") {
                return reinterpret_cast<void*>(+[](const char* folder) {
                    static std::string studio_mods;
                    if (folder != nullptr && folder[0] != '\0') {
                        studio_mods = folder;
                        deadrac_game_mods_dir = studio_mods.c_str();
                    }
                    ++deadrac_game_mods_generation;
                });
            }
            return reinterpret_cast<void*>(deadrac_guest_function_named(name));
        };
        game.sync = sync_dll_mods;
        log::header(std::format("dll mods  {}", dll_mods::load(g_options.dll_mods, game)));

        // A texture pack in the folder enhanced-textures, a mod with a switch as the others.
        if (renderer::pcsx2_pack::has_extra()) {
            dll_mods::add_switch(
                "enhanced-textures", "Enhanced textures", true, renderer::pcsx2_pack::use_extra
            );
        }
        show_dll_mods();
        std::atexit([] { dll_mods::unload(); });
    }
}

}  // namespace

#if defined(_WIN32)
// winmm's timer resolution, without windows.h (its macros clash with the port's names).
extern "C" __declspec(dllimport) unsigned int __stdcall timeBeginPeriod(unsigned int);
#pragma comment(lib, "winmm.lib")
#endif

namespace {

// The game's code as the EE's floating point unit runs it: every operation rounds toward zero
// (the EE has no other mode). A counter the game steps by 0.1 lands on the other side of zero
// when rounded to nearest (a moby of rac1's level 6 shrank to a negative scale). Nor has it
// denormals: they are zero (docs/port/HARDWARE_SEMANTICS.md, item 1).
// OPENRAC_ROUND_NEAREST=1 and OPENRAC_DENORMALS=1 keep the host's ways, to compare.
int run_game_as_the_ee() {
    crash::prepare_thread();  // the game may run on a thread of its own (platform/pump.h)
    deadrac_ee_float_mode(env::flag(env::Var::RoundNearest), env::flag(env::Var::Denormals));
    return deadrac_game_run();
}

// Keep arena selection in step with lib/cdvd.c's virtual.tsv reader: only a usable row
// routes reads outside the disc and needs the expanded guest RAM path.
bool has_virtual_sector_mappings(const fs::path& mount) {
    std::ifstream input(mount / "virtual.tsv");
    std::string line;

    // Ends at the end of the file or at the first usable row.
    while (std::getline(input, line)) {
        unsigned first = 0;
        unsigned count = 0;
        // The same 2047-character name limit as lib/cdvd.c's reader.
        char name[2048] = {};

        // A usable row has a first sector, a name and a count above zero.
        if (std::sscanf(line.c_str(), "%u\t%u\t%2047[^\t\r\n]", &first, &count, name) == 3
            && count != 0) {
            return true;
        }
    }

    return false;
}

// Hands the game the custom map the command line asks for: it starts on that map, with no save. A
// ship map test plays the map as a destination instead.
void use_custom_map() {
    static struct deadrac_map_config map_config{};

    // A custom map from the command line starts the game on that map, with no save.
    if (g_options.custom_map) {
        const CustomMap& map = *g_options.custom_map;

        map_config.name = map.name.c_str();
        map_config.level = map.level;
        std::copy(map.spawn.begin(), map.spawn.end(), map_config.spawn);
        map_config.heading = map.heading;
        map_config.skip_movies = map.skip_movies;
        map_config.skip_cutscenes = map.skip_cutscenes;
        deadrac_game_map = &map_config;
        deadrac_game_start_level = map.level;
        deadrac_game_no_card = 1;

        // A ship map test plays the map as a destination, with its mods folder.
        if (g_options.ship_map) {
            g_options.destinations.push_back(map);
            deadrac_game_map = nullptr;
        }
    }
}

// Hands the game the destinations' registry: a config it reads and a mods folder for each.
void register_destinations() {
    static std::vector<deadrac_map_config> destination_configs;

    // Each destination gets a config the game reads and a mods folder.
    for (const auto& map : g_options.destinations) {
        deadrac_map_config config{};

        config.name = map.name.c_str();
        config.level = map.level;
        std::copy(map.spawn.begin(), map.spawn.end(), config.spawn);
        config.heading = map.heading;
        config.skip_movies = map.skip_movies;
        config.skip_cutscenes = map.skip_cutscenes;
        destination_configs.push_back(config);
        // A ship map test's mods are the mods folder itself; a mod's planet has its own folder.
        g_destination_mounts.push_back(
            (g_options.ship_map ? g_options.mods : g_options.mods / "destinations" / map.id)
                .string()
        );
    }

    // With no destinations the game sees no registry.
    if (!destination_configs.empty()) {
        deadrac_game_destinations = destination_configs.data();
        deadrac_game_destination_count = static_cast<unsigned>(destination_configs.size());

        // A ship map test starts on its planet without a save; mods' planets leave the game as it
        // is: the title, the campaign and its saves, the planets in the ship's menu.
        if (g_options.ship_map) {
            // A level from the command line wins over the first destination's.
            if (deadrac_game_start_level < 0) {
                deadrac_game_start_level = destination_configs.front().level;
            }

            deadrac_game_no_card = 1;
        }
    }
}

// --interface-export: writes the interface from the run files and the disc's files to stdout, and
// returns its result; no game is played.
int run_interface_export() {
    // An export reads the run files and the disc's files and ends: no game is played.
    return export_interface(
        g_options.data / "iso_data" / deadrac_game.game,
        deadrac_game.id,
        g_options.interface_export,
        g_options.interface_runs,
        g_options.interface_only,
        // Each line of the export goes to stdout.
        [](const std::string& line) {
            std::fputs((line + "\n").c_str(), stdout);
            std::fflush(stdout);
        }
    );
}

// Stops the program when the disc's files at `iso` lack the executable `exe` or the sector map:
// the set-up is old or broken.
void check_disc_files(const fs::path& iso, const fs::path& exe) {
    // Without the executable and the sector map the set-up is old or broken, so the program stops.
    if (!fs::exists(exe) || !assets::disc::SectorMap::present(iso)) {
        log::fatalf(
            "{} has no {} and sectors.tsv (the disc's files): set the game up from your disc "
            "again (python3 tools/extractor.py <image> --game {} --extract --proj-path {})",
            iso.string(),
            deadrac_game.serial,
            deadrac_game.game,
            g_options.data.string()
        );
    }

    // The disc's files of another version of the game with the same executable's name (Going
    // Commando's v1.01 and v2.00 both boot SCUS_972.68) start, but every read lands in the other
    // disc's data: textures and models go missing, and a level's WAD stops the game later. The
    // extractor records the version it unpacked (buildinfo.json: "version": "rac2/ntsc2").
    std::ifstream info(iso / "buildinfo.json");
    const std::string text{std::istreambuf_iterator<char>(info), std::istreambuf_iterator<char>()};
    const std::string_view needle = "\"version\": \"";
    const std::size_t at = text.find(needle);

    // An older set-up without the record is not checked.
    if (at == std::string::npos) {
        return;
    }

    const std::size_t start = at + needle.size();
    const std::string version = text.substr(start, text.find('"', start) - start);
    const std::string_view id = deadrac_game.id;
    const std::size_t game_length = std::strlen(deadrac_game.game);
    // "rac2-ntsc" is the extractor's "rac2/ntsc".
    const std::string wanted =
        std::format("{}/{}", deadrac_game.game, id.substr(std::min(id.size(), game_length + 1)));

    // The disc's files of another version stop the program before the game reads them.
    if (version != wanted) {
        log::fatalf(
            "{} holds the disc's files of {}, not of {} ({}): set the game up from its own disc "
            "again (python3 tools/extractor.py <image> --game {} --extract --proj-path {})",
            iso.string(),
            version,
            wanted,
            deadrac_game.title,
            deadrac_game.game,
            g_options.data.string()
        );
    }
}

// --interface-run: notes what the game uses this run and writes its file, for the disc at `iso`,
// at exit. The log says which custom map runs.
void note_run(const fs::path& iso) {
    // --interface-run notes what the game uses this run and writes its file at exit.
    if (!g_options.interface_run.empty()) {
        static fs::path run_disc;

        run_disc = iso;
        start_interface_run(g_options.interface_run);
        std::atexit([] { finish_interface_run(run_disc); });
    }

    // The log says which custom map runs and that the campaign's saves are left alone.
    if (g_options.custom_map) {
        const CustomMap& map = *g_options.custom_map;

        log::info(
            "map {} ({}), template level {}; campaign saving disabled", map.name, map.id, map.level
        );
    }
}

// Makes the guest's RAM, larger than the console's when mods route reads outside the disc, and the
// crash handler; the threads reading a track stop at exit.
void create_guest_memory() {
    std::uint32_t ram_size = GUEST_RAM_SIZE;

    const bool expanded_streams =
        (!g_options.ship_map && !g_options.mods.empty()
         && has_virtual_sector_mappings(g_options.mods))
        || std::any_of(
            g_destination_mounts.begin(), g_destination_mounts.end(), [](const auto& mount) {
                return has_virtual_sector_mappings(mount);
            }
        );

    // Mods that route reads outside the disc need the larger guest RAM for their streams.
    if (expanded_streams) {
        ram_size = GUEST_RAM_EXPANDED_SIZE;
    }

    // The log says when the guest RAM is larger than the console's; >> 20 gives MiB.
    if (ram_size > GUEST_RAM_SIZE) {
        log::info("expanded level streams enabled: guest RAM is {} MiB", ram_size >> 20);
    }

    runtime::Memory::create(ram_size);
    runtime::install_crash_handler();
    // The threads reading a track are stopped before the program exits, whichever way it ends
    // (a window closed, a run of so many frames, an error): a reader that is still working
    // when the globals it uses go is a crash at quit.
    std::atexit(deadrac_sound_stop_readers);
}

// Reads the game's executable `exe` and loads it into the guest's RAM; one that cannot be read or
// loaded stops the program.
void load_executable(const fs::path& exe) {
    std::vector<std::uint8_t> file;
    runtime::ElfImage image;
    std::string reason;

    // An executable that cannot be read or loaded leaves nothing to run, so the program stops.
    if (!runtime::read_file(exe, &file) || !runtime::read_elf(file, &image, &reason)
        || !runtime::load_elf(file, image, &reason)) {
        log::fatalf("{}: {}", exe.string(), reason.empty() ? "cannot be read" : reason);
    }

    log::info(
        "{}: {} segments loaded, entry {:#x}",
        deadrac_game.serial,
        image.segments.size(),
        image.entry
    );
}

// Online co-op (program/coop.h), when the command line asks for it: finds the other player before the
// game starts. Two copies stay the same only with the same settings of what reaches the game's memory.
void start_coop() {
    if (g_options.coop_host == 0 && g_options.coop_join.empty()) {
        return;
    }

    std::string why;
    g_options.dll_mods.clear();
    g_options.no_mods = false;
    g_options.mods.clear();
    g_options.skip_movies = true;

    if (!coop::connect({g_options.coop_host, g_options.coop_join, g_options.coop_code, g_options.cards}, why)) {
        log::fatalf("online co-op: {}", why);
    }

    std::atexit(coop::close);
}

// Hands the game its folders: the disc's files at `iso`, the memory cards (made here) and the
// campaign's mods.
void set_game_folders(const fs::path& iso) {
    static const std::string disc_path = iso.string();
    std::error_code made;

    fs::create_directories(g_options.cards, made);
    static const std::string cards_path = g_options.cards.string();

    deadrac_game_disc_files = disc_path.c_str();
    deadrac_game_card_dir = cards_path.c_str();
    static std::string mods_path = g_options.mods.string();

    // A ship map test's mods belong to its destination, not to the campaign.
    g_campaign_mount = g_options.ship_map ? std::string{} : mods_path;

    // The campaign reads its edited levels from the mods folder, unless this is a ship map test.
    if (!mods_path.empty() && !g_options.ship_map) {
        deadrac_game_mods_dir = mods_path.c_str();
        log::info("edited levels from {}", mods_path);
    }
}

#ifdef OPENRAC_FRONTEND
// Reads the settings for a run with a window: the launcher's HDR over the file's, the game's
// language, the detailed log, enhanced rendering and what comes with it.
void load_settings() {
    settings::load(g_options.settings);

    // The launcher's HDR (Settings > HDR) for this run, over the file's.
    if (const std::string_view hdr = env::value(env::Var::Hdr).value_or(""); !hdr.empty()) {
        // Only off and on are HDR modes; anything else is ignored.
        if (settings::set_hdr_mode(hdr)) {
            log::info("HDR output {} (OPENRAC_HDR)", hdr);
        } else {
            log::warn("OPENRAC_HDR={}: not off or on, ignored", hdr);
        }
    }

    log::header("settings  " + settings::summary(), false);
    // The console's languages game_host.h names (deadrac_game_language): 1 English to 5
    // Italian.
    constexpr int kFirstLanguage = 1;
    constexpr int kLastLanguage = 5;

    // The language the game last had (game_host.h): what the console's setting says at start.
    deadrac_online.version = build_info::version();
#if defined(__ANDROID__) || defined(OPENRAC_IOS)
    deadrac_online.input = 5;
#else
    deadrac_online.input = 4;
#endif
    deadrac_game_language = std::clamp(
        settings::game_option("game_language", kFirstLanguage), kFirstLanguage, kLastLanguage
    );

    // The settings can ask for the detailed log; a level already more detailed stays.
    if (settings::get().verbose_log && log::level() > log::Level::Verbose) {
        log::set_level(log::Level::Verbose);
        log::info("the settings ask for the detailed log (verbose_log = 1)");
    }
}

// Chooses enhanced rendering now, before the window makes its first shader, with the fur view and
// the light probes that exist only with it.
void choose_enhanced_rendering() {
    // Purist mode disables game modifications. The renderer and texture packs stay independent.
    // Switched off in the game (enhanced_graphics), the next start draws with OpenGL again.
    if (settings::get().enhanced_rendering && settings::get().enhanced_graphics) {
        gl::set_enhanced_rendering(true);
    }

    // The fur view and the light probes exist only with enhanced rendering.
    if (gl::enhanced_rendering_enabled()) {
        // A fur diagnostic from the start, for hidden runs (the drawer's Diagnostics
        // otherwise).
        enhanced::set_fur_debug_view(
            static_cast<enhanced::FurDebug>(env::integer(env::Var::FurView, 0))
        );
        // Without --probes, the prepared lighting beside the game's data, when it is there.
        if (g_options.probes.empty() && !g_options.data.empty()) {
            const auto beside = g_options.data / "probes" / deadrac_game.id;
            std::error_code none;

            if (std::filesystem::is_directory(beside, none)) {
                g_options.probes = beside;
            }
        }

        lighting::set_probe_root(g_options.probes);
        // A level's bake is read while the level is already drawn (original lighting until
        // then), so that its first picture waits for none of it.
        lighting::set_probe_background_load(true);
        log::info(
            "enhanced rendering on (Vulkan only); probe bakes from {}",
            g_options.probes.empty() ? std::string("nowhere") : g_options.probes.string()
        );
    }
}

// Keeps the caches (shaders, pipelines, the pictures met) with the game, in shader-cache of its
// data folder, so that they stay with the build. The first time, what the system's cache folder
// already holds is copied there; that one is left as it is.
void keep_caches_with_game() {
    // Without a data folder the system's place is used.
    if (g_options.data.empty()) {
        return;
    }

    const fs::path before = cache_folder();
    const fs::path folder = fs::absolute(g_options.data) / "shader-cache";
    std::error_code error;

    // Made already by an earlier run (or by the known setups that come with the game alone).
    if (!fs::exists(folder / "gl_states", error)) {
        fs::create_directories(folder, error);

        // Copied, not moved: another build may still use it.
        if (!error && fs::exists(before, error)) {
            fs::copy(
                before,
                folder,
                fs::copy_options::recursive | fs::copy_options::skip_existing,
                error
            );
        }
    }

    // A folder that cannot be written leaves the system's in use.
    if (!fs::is_directory(folder, error)) {
        log::warn("shader cache: {} cannot be made", folder.string());
        return;
    }

    use_cache_folder(folder);
    log::info("shader cache: {}", folder.string());
}

// A texture pack (docs/port/TEXTURE_PACKS.md): <data>/texture_packs/<game id>/ and a PCSX2
// pack. They follow the texture_pack setting (the launcher's Textures switch), not
// --no-mods: pictures never change game logic. OPENRAC_DUMP_TEXTURES=DIR writes every
// texture under the names a pack uses.
void configure_texture_packs() {
    const auto dump = env::value(env::Var::DumpTextures);
    const bool use_packs = settings::get().texture_pack;

    // SVG text is drawn in Inter, the menu's typeface, or in Orbitron when an SVG names it.
    renderer::pack_pictures::add_svg_font("Inter", {deadrac_font_inter, deadrac_font_inter_size});
    renderer::pack_pictures::add_svg_font(
        "Orbitron", {deadrac_font_orbitron, deadrac_font_orbitron_size}
    );

    // The own pack may bring typefaces for its SVG text.
    if (use_packs && settings::get().own_texture_pack) {
        renderer::pack_pictures::add_svg_fonts(
            g_options.data / "texture_packs" / deadrac_game.id / "fonts"
        );
    }

    const auto pcsx2 = env::path(env::Var::Pcsx2TexturePack);

    renderer::pcsx2_pack::set_loading(
        settings::get().pcsx2_pack_background, settings::get().pcsx2_pack_precache
    );
    renderer::pcsx2_pack::configure(
        use_packs && pcsx2 ? *pcsx2 : fs::path{},
        texture_pack_load<true>,
        use_packs && !g_options.dll_mods.empty() ? g_options.dll_mods / "enhanced-textures"
                                                 : fs::path{}
    );
    renderer::texture_pack::configure(
        use_packs && settings::get().own_texture_pack
            ? g_options.data / "texture_packs" / deadrac_game.id
            : fs::path{},
        dump ? fs::path(std::string(*dump)) : fs::path{},
        {texture_pack_load<false>,
         texture_pack_save,
         texture_pack_load_gif,
         renderer::pack_pictures::load_ktx2,
         renderer::pack_pictures::load_svg},
        texture_pack_level_name
    );

    // The HUD's and effects' pictures, read in the background from the start (those the
    // last runs showed, once it knows them).
    if (use_packs) {
        renderer::texture_pack::set_play_list(
            cache_folder() / "texture_packs" / (std::string(deadrac_game.id) + ".txt")
        );
        renderer::pcsx2_pack::set_play_list(
            cache_folder() / "pcsx2_packs" / (std::string(deadrac_game.id) + ".txt")
        );
    }

    renderer::texture_pack::preload();
    renderer::pcsx2_pack::preload();
}

// The game's sounds (deadrac/sound_engine.h), rendered on the output's thread; with
// OPENRAC_AUDIO_TICKED, by the game's ticks instead (audio_tick).
void start_sound() {
    // Ticked sound has no device: the game's ticks advance it.
    if (audio_ticked()) {
        deadrac_stream_read_at_once(1);
        log::info(
            "OPENRAC_AUDIO_TICKED: no sound device; the sounds advance with the game's ticks"
        );
    } else if (deadrac_coop_on()) {
        // Sounds advance with the ticks, the same in both copies, and are heard all the same.
        deadrac_stream_read_at_once(1);
        open_ticked_sound();
        std::atexit(close_sound);
    } else {
        open_sound();
        std::atexit(close_sound);
    }
}

// Deadlocked started straight into a level the disc does not have (--level 3) stops here with the
// levels there are, before any window: the game itself would look for the level's program and crash.
void check_start_level() {
    const int level = deadrac_game_start_level;

    if (level <= 0 || std::string_view(deadrac_game.game) != "rac4") {
        return;
    }

    const fs::path levels = g_options.levels.empty() ? default_levels(g_options.data)
                                                     : levels_or_flat(g_options.levels);
    const std::string name = std::format("level_{:02}", level);
    // The ship's trip between levels: a folder of its models, with no program to play.
    const bool trip = level == 97;
    std::error_code none;

    // Without the extracted levels there is nothing to look in; a pack may bring a level of its own.
    if (!fs::is_directory(levels, none) || (!trip && fs::is_directory(levels / name, none))
        || (!g_options.mods.empty() && fs::is_directory(g_options.mods / name, none))) {
        return;
    }

    std::vector<std::string> there;
    for (const auto& entry : fs::directory_iterator(levels, none)) {
        const std::string folder = entry.path().filename().string();
        if (entry.is_directory(none) && folder.starts_with("level_") && folder != "level_00"
            && folder != "level_97") {
            there.push_back(folder.substr(6));
        }
    }
    std::sort(there.begin(), there.end());
    std::string list;
    for (const std::string& number : there) {
        list += (list.empty() ? "" : " ") + number;
    }
    const std::string what =
        std::format("There is no level {} on the disc. The levels are: {}", level, list);

    log::error("{}", what);
#ifdef OPENRAC_FRONTEND
    // A scripted run (OPENRAC_HIDDEN) has nobody to press OK.
    if (std::getenv("OPENRAC_HIDDEN") == nullptr) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ratchet: Deadlocked", what.c_str(), nullptr);
    }
#endif
    std::exit(2);
}

// Opens the window, with the settings, the texture packs, the player's controls and the sound,
// loading the mods first when one makes the Vulkan device. True when the mods were loaded here.
bool open_window() {
    std::string why;
    bool mods_loaded = false;

    load_settings();
    choose_enhanced_rendering();
    keep_caches_with_game();
    configure_texture_packs();
    const fs::path levels = g_options.levels.empty() ? default_levels(g_options.data)
                                                     : levels_or_flat(g_options.levels);
    const auto vulkan = mods::vulkan_startup(g_options.plugins, g_options.no_mods);

    // A mod that creates the device must register its callbacks before the window opens.
    if (vulkan.creates_device) {
        deadrac_game_register_functions();
        load_mods();
        mods_loaded = true;
    }

    // Without a window this run cannot go on, so the program stops.
    if (!frontend::open(deadrac_game.id, levels, vulkan.uses_queue, why)) {
        log::fatalf("no window: {}", why);
    }

    g_window = true;
    // The player's controls (controls_store.h): the global file, then the game's own over it.
    frontend::open_controls(g_options.controls, deadrac_game.game);

    // Mods loaded before the window may have asked for the keyboard or cursor.
    if (mods_loaded) {
        apply_early_mod_input();
    }

    // The command line can ask for the debug overlay from the start.
    if (g_options.debug_overlay) {
        frontend::debug_overlay::request();
    }

    // A play the launcher started opens with OpenRAC's logo while the launcher hides.
    frontend::play_intro();
    start_sound();

    return mods_loaded;
}

// Sets up what the game reads with or without a window, then the window when the run has one.
// True when the mods were loaded before the window.
bool set_up_frontend() {
    // The joint poses the game reads (deadrac_game_moby_chain) need its moby layout with or without
    // a window: a run without one read rac2's poses at rac1's offsets, and Notak's chain spawned
    // until the moby pool was full.
    scene::set_moby_anim_fields(host::game_profile(deadrac_game.id).moby_anim_fields());
    scene::set_moby_layer_records(host::game_profile(deadrac_game.id).moby_layer_records());
    scene::set_moby_joint_cache(host::game_profile(deadrac_game.id).moby_joint_cache());
    // The port's own region, which a mod's enemy copies keep their larger pvars in: their joint
    // modifiers and pose layers are read there, not at the RAM address its bits would mask to.
    scene::set_port_memory(GUEST_PORT, runtime::Memory::get().bytes(GUEST_PORT, GUEST_PORT_SIZE));

    // Only a run with a window reads the settings and sets up drawing.
    if (g_options.window) {
        check_start_level();
        return open_window();
    }

    return false;
}
#endif

// [debug tools] --debug-dump FILE (or OPENRAC_DEBUG_DUMP=FILE): opens the file for each frame's
// measurements, with or without a window.
void open_debug_dump() {
    // [debug tools] --debug-dump FILE (or OPENRAC_DEBUG_DUMP=FILE): each frame's measurements, with
    // or without a window.
    if (g_options.debug_dump.empty()) {
        // The environment names the file when the command line does not.
        if (const std::optional<std::string_view> dump = env::value(env::Var::DebugDump)) {
            g_options.debug_dump = *dump;
        }
    }

    // Only a run that asked for measurements opens their file.
    if (!g_options.debug_dump.empty()) {
        std::string why;

        // A file that cannot be opened is warned about and the run goes on.
        if (stats::open_dump(g_options.debug_dump.string(), why)) {
            log::info("frame measurements are written to {}", g_options.debug_dump.string());
        } else {
            log::warn("--debug-dump: {}", why);
        }
    }
}

// Runs the game's main, beside the window's event pump when there is a window, and joins the
// rendering after it returns. Returns what deadrac_game_run returned: 0 when it ran nothing.
int run_game() {
    // What the console's start-up code did before main: the stack and heap are
    // the runtime's, .bss was zeroed by the loader.
    int ran = 0;
#ifdef OPENRAC_FRONTEND
    // A run with a window runs the game beside the event pump; a headless one runs it here.
    if (g_window) {
        // Beside the window's event pump, so the game goes on while the system holds the pump (a
        // window being dragged or sized on Windows: platform/pump.h).
#ifdef OPENRAC_VOICE
        frontend::debug_overlay::install_voice();
#endif
        ran = platform::run_pumped([](void*) { return run_game_as_the_ee(); }, nullptr);
    } else {
        ran = run_game_as_the_ee();
    }
#else
    ran = run_game_as_the_ee();
#endif
#ifdef OPENRAC_FRONTEND
    // A returning game must join rendering before process-static graphics state is destroyed.
    if (g_window) {
#ifdef OPENRAC_VOICE
        frontend::debug_overlay::close_voice();
#endif
        frontend::close();
    }
#endif

    return ran;
}

// --check-levels: reads the levels as the window does and returns the check's result. A build
// without the window cannot, and stops.
int run_level_check() {
#ifdef OPENRAC_FRONTEND
    return check_levels(
        g_options.levels.empty() ? default_levels(g_options.data)
                                 : levels_or_flat(g_options.levels),
        g_options.mods
    );
#else
    log::fatalf(
        "--check-levels needs a build with the window (it reads the levels as the window does)"
    );
#endif
}

// Loads the mods not loaded before the window (`mods_loaded`), hands the game its level programs
// and runs it. Returns the program's exit code: 2 when this game's main is not known.
int play(bool mods_loaded) {
    // The log says when the run has no window.
    if (!g_window) {
        log::info("display startup: headless (no SDL window)");
    }

    open_debug_dump();

    // Mods not loaded before the window load now, once the game's functions are registered.
    if (!mods_loaded) {
        deadrac_game_register_functions();
        load_mods();
    }

    deadrac_guest_set_overlay_source(deadrac_game_loaded_overlay);
    deadrac_guest_set_level_programs(load_level_program);
    deadrac_guest_stop_on_missing(g_options.keep_going ? 0 : 1);
    std::atexit(finish);
    const int ran = run_game();

    // A game with no known main ran nothing; exit code 2 says so.
    if (!ran) {
        log::error(
            "{}'s main is not known yet: port/game/{}/hostgen.json has no \"entry\"",
            deadrac_game.title,
            deadrac_game.id
        );
        return 2;
    }

    return 0;
}

}  // namespace

// Starts the program: reads the command line, loads the game and runs its main. 2 when this
// game's main is not known; a level check or an interface export returns its own result.
int main(int argc, char** argv) {
#if defined(OPENRAC_IOS)
    auto ios_arguments = deadrac::platform::ios_arguments();
    std::vector<char*> ios_argv;

    // The app's arguments stand in for a command line, which iOS does not give.
    for (auto& argument : ios_arguments) {
        ios_argv.push_back(argument.data());
    }

    argc = static_cast<int>(ios_argv.size());
    ios_argv.push_back(nullptr);
    argv = ios_argv.data();
#endif
    profiling::thread_name("Game");
#if defined(_WIN32)
    // Windows sleeps in steps of 15.6 ms unless a program asks for 1 ms: the wait for the next
    // 20 ms tick would overshoot by up to a step, and the frames stagger.
    timeBeginPeriod(1);
#endif
    g_options = parse(argc, argv);
    use_custom_map();
    register_destinations();

    // --check-levels reads the levels and ends without playing.
    if (g_options.check_levels) {
        return run_level_check();
    }

    // --interface-export writes the interface and ends.
    if (!g_options.interface_export.empty()) {
        return run_interface_export();
    }

    // The session's log first, so that a game that cannot start says why in it (on Android the
    // only place the player can read it, through the launcher).
    open_session(argc, argv);
#ifdef OPENRAC_FRONTEND
    // A play the launcher started: its session, and a game that outlives a closed launcher.
    platform::launcher_session::start();
#endif
    // The part of the game built from the disc, before any of its code runs, and after the log is
    // open so that one that does not load says why there.
    load_asm_part(g_options);
    // The disc's files and their sector map (tools/deadrac_common/disc_files.py): the game reads
    // its sectors from them, never from the image. A set-up made before the map was written
    // (or with --boot-only) has to be made again.
    const fs::path iso = g_options.data / "iso_data" / deadrac_game.game;
    const fs::path exe = iso / deadrac_game.serial;

    check_disc_files(iso, exe);
    log::info("{}: {}", program_name(), deadrac_game.title);
    note_run(iso);
    create_guest_memory();
    load_executable(exe);
    start_coop();
    set_game_folders(iso);
    // The mods load before the window only for a mod that makes the Vulkan device.
#ifdef OPENRAC_FRONTEND
    const bool mods_loaded = set_up_frontend();
#else
    const bool mods_loaded = false;
#endif

    return play(mods_loaded);
}
