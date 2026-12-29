// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The menu on a desktop (debug/overlay.h), a DreadZone console: the menu key (` by default, the
// controller's R4) slides a column of tabs in from the window's left. Beside it a panel holds the
// open tab's entries (menu_catalog.h) on plates, drawn by debug/menu_ui.h as the touch screen's
// drawer draws them. The right stays open for the background picture (menu_background), with what
// the entry under the pointer or the focus does on a small panel at its foot. The game waits while
// it is open.

#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <filesystem>
#include <cmath>
#include <format>
#include <imgui.h>
#include <imgui_internal.h>  // ShadeVertsLinearColorGradientKeepAlpha
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>
#include <stb_image.h>

#include "common/build_info.h"
#include "debug/menu_ui.h"
#include "frontend.h"
#include "deadrac/game_host.h"
#include "renderer/ui/backdrop_blur.h"
#include "renderer/ui/photo_prints.h"

// The menu's background as bytes (cmake/Games.cmake, deadrac_menu_pictures, from
// game/common/pictures/); its size is 0 in a build without it.
// NOLINTBEGIN(readability-identifier-naming): CMake-generated symbols, frozen names (Games.cmake)
extern const unsigned char deadrac_menu_background[];
extern const unsigned int deadrac_menu_background_size;

// NOLINTEND(readability-identifier-naming)

namespace deadrac::frontend::debug_overlay {

namespace {

// How long the controller's quit button is held to quit, in seconds.
constexpr float kQuitHold = 1.0f;

// A tab of the bar: one of the catalog's, or a mod's menu (mods::developer_menus).
struct BarTab {
    std::string name;
    int catalog = -1;  // menu::Tab, or -1
    int mod = -1;      // the mod menu's index, or -1
    int chip = 0;      // Chip: one of the bar's buttons, or 0
};

// After the tabs, L1 and R1 also reach the bar's two buttons at its right: Quit game (its page
// asks first) and Resume.
enum Chip : int {
    kQuitPage = 1,
    kResumePage = 2
};

// The tabs with something to show now: the catalog's in order, then the mods'.
std::vector<BarTab> bar_tabs() {
    std::vector<BarTab> tabs;

    // The catalog's tabs before Program; Program holds Quit, which the bar shows as a button of its
    // own.
    for (int t = 0; t < static_cast<int>(menu::Tab::Program); ++t) {
        // A tab with nothing to show on a desktop gets no place on the bar.
        if (tab_shown(static_cast<menu::Tab>(t), menu::kDesktop)) {
            tabs.push_back({menu::tab_name(static_cast<menu::Tab>(t)), t, -1});
        }
    }

    // Each mod's developer menu is a tab after the catalog's.
    for (int i = 0; i < mod_menu_count(); ++i) {
        tabs.push_back({mod_menu_title(i), -1, i});
    }

    return tabs;
}

// The background picture: where it is read from, and its size once it is on the GPU.
struct Background {
    std::filesystem::path path;  // The player's own; empty: the one built into the game.
    bool none = false;           // No picture can be read: the blurred game is the background.
    int width = 0;
    int height = 0;
};

// The menu's background, set by menu_background before the first frame.
Background& background() {
    static Background picture;

    return picture;
}

// The background's texture, read the first time; 0 when no picture can be read, which is then not
// tried again.
unsigned background_texture() {
    namespace prints = renderer::ui::photo_prints;
    Background& picture = background();

    // None that can be read.
    if (picture.none) {
        return 0;
    }

    unsigned texture = prints::get(prints::kMenuBackground);

    // On the GPU already.
    if (texture != 0) {
        return texture;
    }

    int channels = 0;
    stbi_uc* pixels = nullptr;

    // The player's own picture first.
    if (!picture.path.empty()) {
        const std::u8string name = picture.path.u8string();

        pixels = stbi_load(
            reinterpret_cast<const char*>(name.c_str()),
            &picture.width,
            &picture.height,
            &channels,
            4
        );
    }

    // Without one, or with one that is not a picture: the game's.
    if (pixels == nullptr && deadrac_menu_background_size > 0) {
        pixels = stbi_load_from_memory(
            deadrac_menu_background,
            static_cast<int>(deadrac_menu_background_size),
            &picture.width,
            &picture.height,
            &channels,
            4
        );
    }

    // At most 8192 a side, which every GPU takes.
    if (pixels != nullptr && picture.width <= 8192 && picture.height <= 8192) {
        const std::size_t bytes =
            static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height) * 4;

        run_graphics([&] {
            texture = prints::put(
                prints::kMenuBackground,
                picture.width,
                picture.height,
                std::span<const std::uint8_t>(pixels, bytes)
            );
        });
    }

    stbi_image_free(pixels);

    // Unreadable: the menu goes on without it.
    if (texture == 0) {
        picture.none = true;
    }

    return texture;
}

// A tab or a button of the menu's column over `size` at the cursor: `number` small before its
// name (none when empty), cut corners, the open one filled with the accent. `held` fills it from
// the left, 0 to 1; `ink` is its text's colour while it is not open. True when clicked.
struct RailLook {
    std::string number;
    ImU32 ink = 0;
    bool open = false;
    float held = 0.0f;
};

bool rail_button(const char* name, ImVec2 size, const RailLook& look) {
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(name, size);
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float hover =
        tween(item_part("hover"), ImGui::IsItemHovered() && !look.open ? 1.0f : 0.0f, kFast);
    const float on = tween(item_part("on"), look.open ? 1.0f : 0.0f, kMedium);
    const float cut = dp(10.0f);
    // The open one, and the one under the pointer, stand out to the right.
    const ImVec2 b(a.x + size.x - dp(10.0f) * (1.0f - std::max(on, hover * 0.5f)), a.y + size.y);

    cut_fill(
        list,
        a,
        b,
        ui_colors::mix(
            ui_colors::fade(ui_colors::mix(ui().panel, ui().control_card_hi, hover), 0.82f),
            ui().amber,
            on
        ),
        cut
    );
    cut_frame(list, a, b, ui_colors::mix(ui().line, ui().gold, on), cut, 1.0f);

    // Held on the controller: filling up to the moment it acts.
    if (look.held > 0.0f) {
        list->PushClipRect(a, ImVec2(a.x + (b.x - a.x) * look.held, b.y), true);
        cut_fill(list, a, b, ui_colors::fade(look.ink, 0.45f), cut);
        list->PopClipRect();
    }

    const float middle = a.y + size.y * 0.5f;
    float x = a.x + dp(18.0f);
    ImFont* small = menu_fonts.small;

    // The number, dimmer than the name.
    if (!look.number.empty()) {
        const float high = small->FontSize;

        list->AddText(
            small,
            high,
            ImVec2(x, std::round(middle - high * 0.5f)),
            ui_colors::mix(ui().dim, ui().bar_label, on),
            look.number.c_str()
        );
        x += dp(28.0f);
    }

    // The name in capitals, smaller when the column is too narrow for it.
    ImFont* font = menu_fonts.head;
    const std::string shown = capitals(name);
    const float room = b.x - x - dp(12.0f);
    const float full = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, shown.c_str()).x;
    const float text = font->FontSize * std::min(0.9f, room / std::max(full, 1.0f));

    list->AddText(
        font,
        text,
        ImVec2(std::round(x), std::round(middle - text * 0.5f)),
        ui_colors::mix(ui_colors::mix(look.ink, ui().text, hover), ui().bar_ink, on),
        shown.c_str()
    );

    return pressed;
}

// Text in `font` at `at` in the window's list, wrapped at `wrap`: the height it took.
float text_block(ImFont* font, ImVec2 at, ImU32 ink, const char* text, float wrap) {
    ImGui::GetWindowDrawList()->AddText(font, font->FontSize, at, ink, text, nullptr, wrap);
    return font->CalcTextSizeA(font->FontSize, FLT_MAX, wrap, text).y;
}

// Small capitals with room between the letters, as the launcher's section numbers and kickers;
// in the accent's light amber, which reads on the dark panels for every game.
void kicker(ImDrawList* list, ImVec2 at, ImU32 ink, const std::string& text) {
    ImFont* font = menu_fonts.small;
    // The kicker's letters are 1.6 dp apart.
    const float gap = dp(1.6f);
    float x = at.x;

    // Each letter in capitals, drawn alone so the gap goes between letters.
    for (const char c : text) {
        const char up[2] = {static_cast<char>(std::toupper(static_cast<unsigned char>(c))), 0};

        list->AddText(font, font->FontSize, ImVec2(x, at.y), ink, up);
        x += font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, up).x + gap;
    }
}

// Returns `c` faded by how far the help has come in, `in` (0 to 1): a fifth of it shows at first.
ImU32 fade_in(ImU32 c, float in) {
    return ui_colors::fade(c, 0.2f + 0.8f * in);
}

// Draws the help panel's ground over [a, b]: a dark plate with cut corners, warning stripes along
// its top and a lit corner.
void help_ground(ImDrawList* list, ImVec2 a, ImVec2 b) {
    const float cut = dp(18.0f);

    cut_fill(list, a, b, ui_colors::fade(ui().ink_deep, 0.84f), cut);
    cut_frame(list, a, b, ui().line_strong, cut, 1.0f);
    list->AddLine(ImVec2(b.x, b.y - cut), ImVec2(b.x - cut, b.y), ui().amber, dp(3.0f));
    hazard_strip(
        list,
        ImVec2(a.x + dp(26.0f), a.y + dp(10.0f)),
        ImVec2(b.x - dp(20.0f), a.y + dp(17.0f)),
        ui_colors::fade(ui().brand, 0.8f)
    );
}

// Returns how far the help of the entry under the pointer has risen into place, 0 to 1, after this
// frame's step.
float help_rise() {
    // A new entry's help rises into place and fades in.
    MenuMotion& m = s.menu_motion;

    // Another entry, or another row of one, starts its help's rise again.
    if (m.help_of != s.menu_hover || m.help_title != s.menu_hover_title) {
        m.help_of = s.menu_hover;
        m.help_title = s.menu_hover_title;
        m.help = 0.0f;
    }

    m.help = std::min(1.0f, m.help + ImGui::GetIO().DeltaTime / kMedium);

    // The rise eases out (a cubic), as the launcher's pages do.
    return 1.0f - std::pow(1.0f - m.help, 3.0f);
}

// Draws the Quit page's question from `at`, wrapped at `wrap`, faded in by `in`.
void quit_help(ImDrawList* list, ImVec2 at, float wrap, float in) {
    const float x = at.x;
    float y = at.y;

    // The Quit page's question, where an option's details are.
    kicker(list, ImVec2(x, y), fade_in(ui().amber, in), menu::entry(menu::Id::Quit).label);
    y += menu_fonts.small->FontSize + dp(12.0f);
    y += text_block(menu_fonts.head, ImVec2(x, y), fade_in(ui().gold, in), "Quit the game?", wrap);
    y += dp(12.0f);
    list->AddRectFilled(
        ImVec2(x, y), ImVec2(x + dp(36.0f), y + dp(3.0f)), fade_in(ui().amber, in), dp(1.5f)
    );
    y += dp(18.0f);
    text_block(
        menu_fonts.body,
        ImVec2(x, y),
        fade_in(ui().amber, in),
        "Progress since the last save is lost.",
        wrap
    );
}

// Draws the help of the entry under the pointer or the focus from `at`, wrapped at `wrap`, faded
// in by `in`: its tab and section, its label and its help.
void entry_help(ImDrawList* list, ImVec2 at, float wrap, float in) {
    const float x = at.x;
    float y = at.y;
    const auto id = static_cast<menu::Id>(s.menu_hover);
    const menu::Entry& e = menu::entry(id);

    kicker(
        list,
        ImVec2(x, y),
        fade_in(ui().amber, in),
        std::string(menu::tab_name(e.tab)) + "  /  "
            + (s.menu_hover_section.empty() ? std::string(e.section) : s.menu_hover_section)
    );
    y += menu_fonts.small->FontSize + dp(12.0f);
    const bool own = !s.menu_hover_title.empty();
    const std::string label = own ? s.menu_hover_title : entry_label(id, menu::kDesktop);

    y += text_block(menu_fonts.head, ImVec2(x, y), fade_in(ui().gold, in), label.c_str(), wrap);
    y += dp(12.0f);
    list->AddRectFilled(
        ImVec2(x, y), ImVec2(x + dp(36.0f), y + dp(3.0f)), fade_in(ui().amber, in), dp(1.5f)
    );
    y += dp(18.0f);
    text_block(
        menu_fonts.body,
        ImVec2(x, y),
        fade_in(ui().soft, in),
        own ? s.menu_hover_help.c_str() : e.help,
        wrap
    );
}

// The help panel over [a, b]: what the entry under the pointer or the focus is and does.
void help_pane(ImVec2 a, ImVec2 b, bool mod_tab, int chip) {
    ImDrawList* list = ImGui::GetWindowDrawList();

    help_ground(list, a, b);
    const float pad = dp(26.0f);
    const float in = help_rise();

    // The help starts 34 dp down, rising the last 8 dp as it fades in.
    const float y = a.y + dp(34.0f) + dp(8.0f) * (1.0f - in);
    const float wrap = b.x - a.x - pad * 2.0f;

    // On Quit's page the pane asks the question.
    if (chip == kQuitPage) {
        quit_help(list, ImVec2(a.x + pad, y), wrap, in);
    } else if (s.menu_hover >= 0 && s.menu_hover < menu::kIds) {
        // An entry under the pointer or the focus: its tab and section, its label and its help.
        entry_help(list, ImVec2(a.x + pad, y), wrap, in);
    } else {
        // No entry under the pointer: a mod's tab says what its items are, any other tab how to see
        // help.
        const char* line = mod_tab ? "Switches work at once, while you play, and are remembered."
                                   : "Point at an option, or move to it with the arrow keys or a "
                                     "controller, to see what it does here.";
        text_block(menu_fonts.body, ImVec2(a.x + pad, y), fade_in(ui().dim, in), line, wrap);
    }

    // At its foot, over a hairline: what draws the picture.
    ImFont* body = menu_fonts.body;
    // The foot line is 1.4 lines of text high, over a hairline 14 dp above it.
    const float line = body->FontSize * 1.4f;
    const float foot = b.y - pad - line;

    list->AddLine(
        ImVec2(a.x + pad, foot - dp(14.0f)), ImVec2(b.x - pad, foot - dp(14.0f)), ui().line
    );
    list->AddText(
        body,
        body->FontSize,
        ImVec2(a.x + pad, foot),
        ui().dim,
        menu_graphics_line().c_str(),
        nullptr,
        wrap
    );
}

// The open tab's name over its rows, large, with its place among the tabs before it.
void tab_title(const std::string& name, int index, int count) {
    ImDrawList* list = ImGui::GetWindowDrawList();
    const ImVec2 at = ImGui::GetCursorScreenPos();

    ImGui::Dummy(ImVec2(0.0f, dp(22.0f)));
    const std::string place = std::format("{:02} / {:02}", index + 1, count);

    kicker(list, ImVec2(at.x + dp(4.0f), at.y + dp(22.0f)), ui().amber, "DreadZone console   " + place);
    ImFont* title = menu_fonts.title;

    list->AddText(
        title,
        title->FontSize,
        ImVec2(at.x + dp(2.0f), at.y + dp(22.0f) + menu_fonts.small->FontSize + dp(6.0f)),
        ui().text,
        capitals(name).c_str()
    );
    // Warning stripes under the title.
    const float under = at.y + dp(22.0f) + menu_fonts.small->FontSize + dp(12.0f) + title->FontSize;

    hazard_strip(
        list,
        ImVec2(at.x + dp(2.0f), under),
        ImVec2(at.x + ImGui::GetContentRegionAvail().x, under + dp(6.0f)),
        ui().brand
    );
    ImGui::Dummy(ImVec2(0.0f, menu_fonts.small->FontSize + dp(18.0f) + title->FontSize));
}

// Where the game comes from, at the screen's foot on the right while the menu is open: the engine's
// version and commit, the game and its disc.
void version_corner(const ImGuiViewport* viewport, float shown) {
    ImDrawList* list = ImGui::GetForegroundDrawList();
    ImFont* font = menu_fonts.small;

    const std::string first =
        std::format("Engine {}  ·  {}", build_info::version(), build_info::commit());
    const std::string second = std::format("{}  ·  {}", deadrac_game.title, deadrac_game.serial);
    const float pad = dp(18.0f);
    // Two lines at 1.45 times the small font, 18 dp in from the corner.
    const float line = font->FontSize * 1.45f;
    const float right = viewport->Pos.x + viewport->Size.x - pad;
    const float foot = viewport->Pos.y + viewport->Size.y - pad;
    const ImU32 strong = ui_colors::fade(ui().soft, shown);
    const ImU32 quiet = ui_colors::fade(ui().dim, shown);
    const ImVec2 one = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, first.c_str());
    const ImVec2 two = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, second.c_str());

    list->AddText(font, font->FontSize, ImVec2(right - two.x, foot - line), strong, second.c_str());
    list->AddText(
        font, font->FontSize, ImVec2(right - one.x, foot - line * 2.0f), quiet, first.c_str()
    );
}

}  // namespace

// The make of the first controller connected (SDL's), for the names its buttons wear.
SDL_GamepadType pad_type() {
    SDL_GamepadType type = SDL_GAMEPAD_TYPE_STANDARD;
    int count = 0;

    // SDL lists the controllers connected; with none, a standard pad's names are used.
    if (SDL_JoystickID* pads = SDL_GetGamepads(&count)) {
        // The first one connected names the buttons.
        if (count > 0) {
            type = SDL_GetGamepadTypeForID(pads[0]);
        }

        SDL_free(pads);
    }

    return type;
}

// A controller's button as it is printed on a pad of `type`: A, Cross, B ...; its shoulders as
// that make names them.
PadMake pad_make(SDL_GamepadType type) {
    const bool sony = type == SDL_GAMEPAD_TYPE_PS3 || type == SDL_GAMEPAD_TYPE_PS4
                      || type == SDL_GAMEPAD_TYPE_PS5;
    const bool nintendo = type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO
                          || type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR;

    // A Sony pad, a Nintendo pad, or any other pad, which goes by Xbox's names.
    if (sony) {
        return PadMake::Sony;
    }

    return nintendo ? PadMake::Nintendo : PadMake::Xbox;
}

const char* make_name(PadMake make, const char* sony, const char* nintendo, const char* xbox) {
    // Each make's own name.
    switch (make) {
        case PadMake::Sony:
            return sony;
        case PadMake::Nintendo:
            return nintendo;
        case PadMake::Xbox:
            return xbox;
    }

    return xbox;  // not reached: every make is named above
}

std::string pad_name(SDL_GamepadType type, SDL_GamepadButton button) {
    const PadMake make = pad_make(type);

    // The shoulders, which SDL gives no label: each make's own names.
    // NOLINTNEXTLINE(clang-diagnostic-switch-enum): the default is every button but the shoulders
    switch (button) {
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
            // A Sony pad's name, a Nintendo pad's, or an Xbox pad's.
            return make_name(make, "L1", "L", "LB");
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
            // The same for the right shoulder.
            return make_name(make, "R1", "R", "RB");
        // Any other button goes by its label (below).
        default:
            break;
    }

    // The face buttons by what a pad of this make has printed on them.
    switch (SDL_GetGamepadButtonLabelForType(type, button)) {
        case SDL_GAMEPAD_BUTTON_LABEL_A:
            return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B:
            return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X:
            return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y:
            return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
            return "Cross";
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
            return "Circle";
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
            return "Square";
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
            return "Triangle";
        // A button with no letter or shape printed on it.
        case SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN:
        default:
            return "?";
    }
}

namespace {

// What the buttons do, along the screen's foot on the left while the menu is open: the
// controller's when it was the last used, else the keyboard's. Each as a key cap and its use.
void hints(const ImGuiViewport* viewport, float shown) {
    // One hint: the caps and what they do.
    struct Hint {
        std::vector<std::string> keys;  // each its own cap
        const char* does;               // its use, after the caps
    };

    const bool pad = s.menu_motion.pad;
    std::vector<Hint> list;

    // A controller was used last: its buttons, named for its make.
    if (pad) {
        const SDL_GamepadType type = pad_type();

        list = {
            {{pad_name(type, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER),
              pad_name(type, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)},
             "Tabs"},
            {{pad_name(type, SDL_GAMEPAD_BUTTON_SOUTH)}, "Select"},
            {{"\u2190", "\u2192"}, "Change"},
            {{pad_name(type, SDL_GAMEPAD_BUTTON_EAST)}, "Back to the game"},
            {{pad_name(type, SDL_GAMEPAD_BUTTON_NORTH)}, "Hold to quit"},
        };
    } else {
        // Else the keyboard's keys.
        list = {
            {{"PgUp", "PgDn"}, "Tabs"},
            {{"Enter"}, "Select"},
            {{"\u2190", "\u2192"}, "Change"},
            {{"Esc"}, "Back to the game"},
        };
    }

    ImDrawList* draw = ImGui::GetForegroundDrawList();
    ImFont* body = menu_fonts.body;
    const float edge = dp(18.0f);
    float x = viewport->Pos.x + edge;
    const float middle = viewport->Pos.y + viewport->Size.y - edge - key_cap_height() * 0.5f;

    // Each hint in turn: its caps 4 dp apart, its words, then 22 dp to the next.
    for (const Hint& hint : list) {
        // The hint's caps side by side.
        for (const std::string& key : hint.keys) {
            x += key_cap(draw, x, middle, key, shown) + dp(4.0f);
        }

        const ImVec2 size = body->CalcTextSizeA(body->FontSize, FLT_MAX, 0.0f, hint.does);

        draw->AddText(
            body,
            body->FontSize,
            ImVec2(x + dp(4.0f), beside_caps(body, middle)),
            ui_colors::fade(ui().soft, shown),
            hint.does
        );
        x += dp(4.0f) + size.x + dp(22.0f);
    }
}

}  // namespace

// The game under the menu blurred (as the launcher's header blurs its page) and dimmed, more at
// the foot and the sides, so the menu stands out of it: the desktop window's and the drawer's.
void game_backdrop(const ImGuiViewport* viewport, const Shown& shown, float ease) {
    // A window with no height, or a menu fully shut, has no backdrop.
    if (viewport->Size.y <= 0.0f || ease <= 0.0f) {
        return;
    }

    ImDrawList* back = ImGui::GetBackgroundDrawList();
    const ImVec2 a = viewport->Pos;
    const ImVec2 b(a.x + viewport->Size.x, a.y + viewport->Size.y);

    // The background picture, over black: as high as the window, moved right so that its middle
    // stands in the open side of the menu.
    if (const unsigned picture = background_texture(); picture != 0) {
        const float shape =
            static_cast<float>(background().width) / static_cast<float>(background().height);
        // At least 72 % of the window's width, for a tall window.
        const float width = std::max(viewport->Size.y * shape, viewport->Size.x * 0.72f);
        const float height = width / shape;
        const float x = a.x + viewport->Size.x * 0.76f - width * 0.6f + dp(40.0f) * (1.0f - ease);
        const float y = a.y + (viewport->Size.y - height) * 0.5f;
        const ImU32 black = ui_colors::fade(ui_colors::rgba(0, 0, 0), ease);

        back->AddRectFilled(a, b, black);
        back->AddImage(
            static_cast<ImTextureID>(picture),
            ImVec2(x, y),
            ImVec2(x + width, y + height),
            ImVec2(0.0f, 0.0f),
            ImVec2(1.0f, 1.0f),
            ui_colors::fade(IM_COL32_WHITE, ease)
        );
        // Its left edge fades into the black, and so does the foot under the hints.
        const ImU32 clear = ui_colors::fade(black, 0.0f);

        back->AddRectFilledMultiColor(
            ImVec2(x, a.y), ImVec2(x + width * 0.35f, b.y), black, clear, clear, black
        );
        back->AddRectFilledMultiColor(
            ImVec2(a.x, b.y - dp(150.0f)), b, clear, clear, black, black
        );
        return;
    }

    const float scale = static_cast<float>(shown.window_height) / viewport->Size.y;
    // Darker at the foot and the sides, so the menu stands out of it. Laid over in the blur's
    // own pass, with its noise: drawn here as gradients, they banded in stripes.
    const ImU32 ink = ui().ink_deep;
    renderer::ui::backdrop_blur::Shade shade;

    // The ink's channels from 0 to 1.
    shade.r = static_cast<float>((ink >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f;
    shade.g = static_cast<float>((ink >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f;
    shade.b = static_cast<float>((ink >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f;
    // How dark: 45 % at the top, 82 % at the foot, 50 % at the sides over 22 % of the width.
    shade.top = 0.45f;
    shade.bottom = 0.82f;
    shade.side = 0.5f;
    shade.side_width = 0.22f;
    // A blur of 9 dp, in the window's own pixels.
    const renderer::ui::backdrop_blur::Picture picture = renderer::ui::backdrop_blur::blur(
        shown.window_width, shown.window_height, shown.window_height, dp(9.0f) * scale, shade
    );

    // With the blur made, its picture is the backdrop.
    if (picture.texture != 0) {
        // The texture's first row is its bottom.
        back->AddImage(
            static_cast<ImTextureID>(picture.texture),
            a,
            b,
            ImVec2(0.0f, 1.0f),
            ImVec2(1.0f, 0.0f),
            ui_colors::fade(IM_COL32_WHITE, ease)
        );
        return;
    }

    // No blur: the same darkening, drawn.
    const ImU32 light = ui_colors::fade(ink, shade.top * ease);
    const ImU32 heavy = ui_colors::fade(ink, shade.bottom * ease);

    back->AddRectFilledMultiColor(a, b, light, light, heavy, heavy);
    const float side = viewport->Size.x * shade.side_width;
    const ImU32 edge = ui_colors::fade(ink, shade.side * ease);
    const ImU32 none = ui_colors::fade(ink, 0.0f);

    back->AddRectFilledMultiColor(a, ImVec2(a.x + side, b.y), edge, none, none, edge);
    back->AddRectFilledMultiColor(ImVec2(b.x - side, a.y), b, none, edge, edge, none);
}

void menu_background(const std::filesystem::path& path) {
    background().path = path;
}

namespace {

// The flags of the menu's windows: fixed in place, with no title, frame or saved settings.
constexpr ImGuiWindowFlags kFixed = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove
                                    | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

// Opens the tab a mod or the menu asked for: a mod's tab by name, or a catalog tab by number.
void open_asked_tab(const std::vector<BarTab>& tabs) {
    // A mod asked for its own menu's tab by name, in lower case: open it.
    if (!s.menu_want_mod_tab.empty() && s.menu_open) {
        // Find the mod's tab of that name.
        for (std::size_t i = 0; i < tabs.size(); ++i) {
            std::string name = tabs[i].name;

            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });

            // Only a mod's tab matches, compared in lower case.
            if (tabs[i].mod >= 0 && name == s.menu_want_mod_tab) {
                s.menu_tab = static_cast<int>(i);
            }
        }

        s.menu_want_mod_tab.clear();
    }

    // A catalog tab asked for by number (menu::Tab): open it with the focus on its rows.
    if (s.menu_want_tab >= 0) {
        // Find the bar's tab for that catalog tab.
        for (std::size_t i = 0; i < tabs.size(); ++i) {
            // This bar tab shows the catalog tab asked for.
            if (tabs[i].catalog == s.menu_want_tab) {
                s.menu_tab = static_cast<int>(i);
                s.menu_focus = true;
            }
        }

        s.menu_want_tab = -1;
    }
}

// Keeps the open tab among the `tab_total` the bar has, and remembers it when it is one of the
// first `tab_count`, the tabs before the buttons.
void settle_tab(int tab_total, int tab_count) {
    s.menu_tab = std::clamp(s.menu_tab, 0, tab_total - 1);

    // The menu opens again at the tab it was on, not at a button's page.
    if (s.menu_tab < tab_count) {
        s.menu_motion.last_tab = s.menu_tab;
    } else if (!s.menu_open) {
        // A shut menu reopens at the last tab it showed, not at a button's page.
        s.menu_tab = std::min(s.menu_motion.last_tab, tab_count - 1);
    }
}

// Takes the open menu's presses of B and a held Y. Returns the tab step of the shoulder buttons
// and Page Up and Page Down: -1, 1, or 0 for none.
int menu_presses() {
    // Tabs back and on: the controller's shoulder buttons, Page Up and Page Down, held or pressed.
    int switch_by = 0;

    // Only an open menu takes the controller's and the keys' presses.
    if (s.menu_open) {
        switch_by = tab_step();

        // B goes back to the game, as the menu's button does (debug_overlay.cpp); Start does not,
        // being the game's pause.
        if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            set_menu(false);
        }

        MenuMotion& m = s.menu_motion;

        // Held for a second, Y is its own confirmation.
        // The hold restarts whenever Y is let go.
        m.quit_hold = ImGui::IsKeyDown(ImGuiKey_GamepadFaceUp)
                          ? m.quit_hold + ImGui::GetIO().DeltaTime
                          : 0.0f;

        // Held long enough: quit.
        if (m.quit_hold >= kQuitHold) {
            m.quit_hold = 0.0f;
            quit_game();
        }
    }

    return switch_by;
}

// The title's letters, drawn as plates: each a few convex pieces on a grid 10 wide and 14 high,
// with its corners cut. Only the letters of RATCHET DEADLOCKED.
struct Plate {
    char letter;
    int points;  // 4 or 5
    std::array<ImVec2, 5> at;
};

constexpr Plate kPlates[] = {
    {'A', 4, {{{0, 3}, {3, 0}, {3, 14}, {0, 14}}}},
    {'A', 4, {{{2, 0}, {8, 0}, {8, 3}, {2, 3}}}},
    {'A', 4, {{{7, 0}, {10, 3}, {10, 14}, {7, 14}}}},
    {'A', 4, {{{2, 7}, {8, 7}, {8, 9.6f}, {2, 9.6f}}}},
    {'C', 4, {{{0, 3}, {3, 0}, {3, 14}, {0, 11}}}},
    {'C', 4, {{{2.6f, 0}, {10, 0}, {9, 3}, {2.6f, 3}}}},
    {'C', 4, {{{2.6f, 11}, {9, 11}, {10, 14}, {2.6f, 14}}}},
    {'D', 4, {{{0, 0}, {3, 0}, {3, 14}, {0, 14}}}},
    {'D', 4, {{{2, 0}, {7.4f, 0}, {7.4f, 3}, {2, 3}}}},
    {'D', 4, {{{2, 11}, {7.4f, 11}, {7.4f, 14}, {2, 14}}}},
    {'D', 4, {{{7, 0}, {10, 3}, {10, 11}, {7, 14}}}},
    {'E', 4, {{{0, 0}, {3, 0}, {3, 14}, {0, 14}}}},
    {'E', 4, {{{2, 0}, {10, 0}, {9, 3}, {2, 3}}}},
    {'E', 4, {{{4, 5.6f}, {9, 5.6f}, {8, 8.4f}, {4, 8.4f}}}},
    {'E', 4, {{{2, 11}, {9, 11}, {10, 14}, {2, 14}}}},
    {'H', 4, {{{0, 0}, {3, 0}, {3, 14}, {0, 14}}}},
    {'H', 4, {{{7, 0}, {10, 0}, {10, 14}, {7, 14}}}},
    {'H', 4, {{{2, 5.6f}, {8, 5.6f}, {8, 8.4f}, {2, 8.4f}}}},
    {'K', 4, {{{0, 0}, {3, 0}, {3, 14}, {0, 14}}}},
    {'K', 5, {{{4, 4.8f}, {6.8f, 0}, {10, 0}, {6, 6.8f}, {4, 6.8f}}}},
    {'K', 5, {{{4, 7.4f}, {6, 7.4f}, {10, 14}, {6.8f, 14}, {4, 9.4f}}}},
    {'L', 4, {{{0, 0}, {3, 0}, {3, 14}, {0, 14}}}},
    {'L', 4, {{{2, 11}, {9, 11}, {10, 14}, {2, 14}}}},
    {'O', 4, {{{0, 3}, {3, 0}, {3, 14}, {0, 11}}}},
    {'O', 4, {{{2.6f, 0}, {7.4f, 0}, {7.4f, 3}, {2.6f, 3}}}},
    {'O', 4, {{{2.6f, 11}, {7.4f, 11}, {7.4f, 14}, {2.6f, 14}}}},
    {'O', 4, {{{7, 0}, {10, 3}, {10, 11}, {7, 14}}}},
    {'R', 4, {{{0, 0}, {3, 0}, {3, 14}, {0, 14}}}},
    {'R', 4, {{{2, 0}, {7.4f, 0}, {7.4f, 3}, {2, 3}}}},
    {'R', 4, {{{7, 0}, {10, 3}, {10, 5.6f}, {7, 8.4f}}}},
    {'R', 4, {{{2, 5.6f}, {7.4f, 5.6f}, {7.4f, 8.4f}, {2, 8.4f}}}},
    {'R', 4, {{{4, 8.2f}, {7.2f, 8.2f}, {10, 14}, {6.8f, 14}}}},
    {'T', 4, {{{0, 0}, {10, 0}, {9, 3}, {1, 3}}}},
    {'T', 4, {{{3.5f, 2.6f}, {6.5f, 2.6f}, {6.5f, 14}, {3.5f, 12}}}},
};

// How the title's lettering is spaced, in the grid's units: a letter and its gap, and its slant.
constexpr float kPlateStep = 11.6f;
constexpr float kPlateHigh = 14.0f;
constexpr float kPlateSlant = 0.2f;

// Draws `word` in plates from its top left `at`, each unit `unit` pixels, from `top` at the letters'
// top to `foot` at their foot.
void plate_word(
    ImDrawList* list, ImVec2 at, float unit, std::string_view word, ImU32 top, ImU32 foot
) {
    const int first = list->VtxBuffer.Size;

    // Each letter's pieces.
    for (std::size_t i = 0; i < word.size(); ++i) {
        const float left = static_cast<float>(i) * kPlateStep;

        for (const Plate& plate : kPlates) {
            // Another letter's.
            if (plate.letter != word[i]) {
                continue;
            }

            // Its corners, leaning to the right.
            for (int p = 0; p < plate.points; ++p) {
                const ImVec2 q = plate.at[static_cast<std::size_t>(p)];

                list->PathLineTo(ImVec2(
                    at.x + (left + q.x + (kPlateHigh - q.y) * kPlateSlant) * unit, at.y + q.y * unit
                ));
            }

            list->PathFillConvex(IM_COL32_WHITE);
        }
    }

    // The colour of each corner by its height, with the alpha of the smoothed edge.
    for (int v = first; v < list->VtxBuffer.Size; ++v) {
        ImDrawVert& vert = list->VtxBuffer[v];
        const float down = (vert.pos.y - at.y) / (kPlateHigh * unit);
        const float alpha = static_cast<float>(vert.col >> IM_COL32_A_SHIFT) / 255.0f;

        vert.col = ui_colors::fade(ui_colors::mix(top, foot, down), alpha);
    }
}

// Draws the game's title from `at`, `width` wide: RATCHET over a larger DEADLOCKED. Returns its
// height.
float draw_title(ImDrawList* list, ImVec2 at, float width) {
    constexpr std::string_view kSmall = "RATCHET";
    constexpr std::string_view kLarge = "DEADLOCKED";
    // DEADLOCKED fills the width, its slant included; RATCHET is a little over half as high.
    const float across = static_cast<float>(kLarge.size()) * kPlateStep - (kPlateStep - 10.0f)
                         + kPlateHigh * kPlateSlant;
    const float large = std::min(width / across, dp(2.3f));
    const float small = large * 0.62f;
    const float second = at.y + kPlateHigh * small + dp(7.0f);
    const ImVec2 shade(dp(1.5f), dp(2.0f));
    const ImU32 dark = ui_colors::mix(ui().ink_deep, ui().brand, 0.3f);

    plate_word(list, at, small, kSmall, ui().text, ui().dim);
    // Stripes fill the line after RATCHET.
    const float after = at.x + (static_cast<float>(kSmall.size()) * kPlateStep + 3.0f) * small;

    hazard_strip(
        list,
        ImVec2(after, at.y + kPlateHigh * small * 0.3f),
        ImVec2(at.x + width, at.y + kPlateHigh * small * 0.7f),
        ui().brand
    );
    // DEADLOCKED over its own dark shade.
    plate_word(list, ImVec2(at.x + shade.x, second + shade.y), large, kLarge, dark, dark);
    plate_word(list, ImVec2(at.x, second), large, kLarge, ui().gold, ui().brand);

    return second + kPlateHigh * large - at.y;
}

// Where the menu's column is, and what is right of it.
struct Rail {
    float right = 0.0f;  // Its right edge on the screen, at rest.
    float top = 0.0f;    // The panels' top.
    float foot = 0.0f;   // The panels' foot, clear of the hints and the version below.
};

// Draws the menu's column, `ease` of the way in from the window's left as it opens: the game's title, the
// first `tab_count` tabs one under the other, and at its foot Resume and Quit game, in a window of
// its own that takes no focus.
Rail draw_rail(float ease, const std::vector<BarTab>& tabs, int tab_count) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float margin = dp(28.0f);
    const float width = std::min(dp(250.0f), viewport->Size.x * 0.24f);
    Rail rail;

    rail.right = viewport->Pos.x + margin + width;
    rail.top = viewport->Pos.y + dp(28.0f);
    rail.foot = std::floor(
        viewport->Pos.y + viewport->Size.y - dp(18.0f) - dp(20.0f)
        - std::max(key_cap_height(), menu_fonts.small->FontSize * 1.45f * 2.0f)
    );
    const float height = std::max(rail.foot - rail.top, dp(60.0f));
    const ImVec2 at(viewport->Pos.x + margin - (margin + width) * (1.0f - ease), rail.top);

    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(ImVec2(std::ceil(width) + 1.0f, height + 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));

    // The column: a window of its own that takes no focus.
    if (ImGui::Begin(
            "DeadRAC menu bar",
            nullptr,
            kFixed | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing
        )) {
        ImDrawList* list = ImGui::GetWindowDrawList();

        const float title = draw_title(list, ImVec2(at.x, at.y + dp(2.0f)), width - dp(4.0f));

        // The tabs and the two buttons share the height left, each at most 44 dp high.
        const float first = at.y + dp(2.0f) + title + dp(20.0f);
        const float gap = dp(6.0f);
        const float apart = dp(16.0f);  // between the tabs and the buttons
        const float room = at.y + height - first - apart;
        const float step = std::min(room / static_cast<float>(tab_count + 2), dp(50.0f));
        const ImVec2 size(width, std::max(step - gap, dp(12.0f)));

        // The tabs from the top; a click opens one and focuses its rows.
        for (int i = 0; i < tab_count; ++i) {
            ImGui::SetCursorScreenPos(ImVec2(at.x, first + step * static_cast<float>(i)));
            const RailLook look{
                .number = std::format("{:02}", i + 1), .ink = ui().soft, .open = i == s.menu_tab
            };

            // The name is the button's.
            if (rail_button(tabs[static_cast<std::size_t>(i)].name.c_str(), size, look)) {
                s.menu_tab = i;
                s.menu_hover = -1;
                s.menu_focus = true;
            }
        }

        // The buttons at the foot. Quit opens its page, which asks first; its fill is the
        // controller's hold.
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height - step * 2.0f + gap));

        // Back to the game.
        if (rail_button(
                "Resume", size, {.number = {}, .ink = ui().amber, .open = s.menu_tab == tab_count + 1}
            )) {
            set_menu(false);
        }

        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height - step + gap));

        // Quit's page.
        if (rail_button(
                menu::entry(menu::Id::Quit).label,
                size,
                {.number = {},
                 .ink = ui().err,
                 .open = s.menu_tab == tab_count,
                 .held = s.menu_motion.quit_hold / kQuitHold}
            )) {
            s.menu_tab = tab_count;
            s.menu_hover = -1;
            s.menu_focus = true;
        }
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);

    return rail;
}

// Returns how far the open tab's page has turned in, 0 to 1, after this frame's step. A tab picked
// now starts its turn from the side of the tab before.
float page_turn() {
    MenuMotion& m = s.menu_motion;

    // A tab picked now: its page comes in from the side of the one before, as the launcher's
    // pages do, at the top of its rows.
    if (m.page_tab != s.menu_tab) {
        // Where a new page comes from: nowhere the first time, else the side of the tab before.
        float from = 0.0f;

        // The first page comes from nowhere; a later one from the side of the tab before.
        if (m.page_tab >= 0) {
            from = s.menu_tab > m.page_tab ? 1.0f : -1.0f;
        }

        m.page_from = from;
        m.page_tab = s.menu_tab;
        m.page = 0.0f;
        m.scroll_target = 0.0f;
        m.scroll_shown = 0.0f;
    }

    // A page turns in 0.38 s, eased out as a cubic.
    m.page = std::min(1.0f, m.page + ImGui::GetIO().DeltaTime / 0.38f);

    return 1.0f - std::pow(1.0f - m.page, 3.0f);
}

// Eases the rows' scroll to where it is sent: by the wheel over the rows, which are [a, b], or by
// the focus moving to a row out of sight (ImGui's own scroll request, taken over here).
void ease_rows_scroll(ImVec2 a, ImVec2 b) {
    const ImGuiIO& io = ImGui::GetIO();
    MenuMotion& m = s.menu_motion;
    const ImGuiWindow* rows = m.rows_window != 0 ? ImGui::FindWindowByID(m.rows_window) : nullptr;

    // No rows drawn yet: nothing to scroll.
    if (rows == nullptr) {
        return;
    }

    const float most = rows->ScrollMax.y;

    // ImGui asked to scroll to the focus: take its target over, 48 dp further on.
    if (s.menu_open && rows->ScrollTarget.y != FLT_MAX) {
        // ImGui brings the focus right inside the edge; a little further, so it stands
        // clear of the edge's fade.
        const float to = rows->ScrollTarget.y - rows->ScrollTargetCenterRatio.y * rows->SizeFull.y;
        // A little further on, in the way the scroll goes.
        const float clear = to > m.scroll_shown ? dp(48.0f) : -dp(48.0f);

        // A target already in place gets no extra.
        m.scroll_target = to + (std::abs(to - m.scroll_shown) > 0.5f ? clear : 0.0f);
    }

    const ImVec2 mouse = io.MousePos;

    // The wheel over the rows scrolls them 120 dp a notch.
    if (s.menu_open && io.MouseWheel != 0.0f && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y
        && mouse.y < b.y) {
        m.scroll_target -= io.MouseWheel * dp(120.0f);
    }

    m.scroll_target = std::clamp(m.scroll_target, 0.0f, most);
    // The scroll eases towards its target, frame rate independent.
    m.scroll_shown += (m.scroll_target - m.scroll_shown) * (1.0f - std::exp(-io.DeltaTime * 14.0f));

    // The last half pixel is skipped so the scroll lands on its target.
    if (std::abs(m.scroll_target - m.scroll_shown) < 0.5f) {
        m.scroll_shown = m.scroll_target;
    }

    ImGui::SetNextWindowScroll(ImVec2(-1.0f, std::round(m.scroll_shown)));
}

// Draws the rows of the open tab's page `tab`, one of `tab_total` tabs: its title, then a button's
// page, the Controls tab, a catalog tab's sections or a mod's items.
void page_rows(const BarTab& tab, int tab_total) {
    tab_title(tab.name, s.menu_tab, tab_total);

    // A button's page puts the focus on "Back to the game" first.
    if (tab.chip != 0 && s.menu_focus) {
        s.quit_focus = true;  // "Back to the game" first
    }

    // A new page focuses its first row.
    if (s.menu_focus) {
        s.menu_focus_first = true;
    }

    // A button's page has no section heading, so it leaves the room one would.
    if (tab.chip != 0) {
        // The space a tab's first section heading leaves under the title.
        ImGui::Dummy(ImVec2(0.0f, dp(14.0f)));
    }

    // Quit's page: its confirmation rows.
    if (tab.chip == kQuitPage) {
        card_begin();
        quit_confirm_rows(false);  // the question is on the right
        card_end();
    } else if (tab.chip == kResumePage) {
        // Resume's page: one row back to the game.
        card_begin();

        // The focus asked for by a new page goes to this row.
        if (s.quit_focus) {
            s.quit_focus = false;
            s.menu_focus_first = true;
        }

        // The row closes the menu.
        if (menu_row("Back to the game")) {
            set_menu(false);
        }

        card_end();
    } else if (tab.catalog == static_cast<int>(menu::Tab::Controls)) {
        // The Controls tab has its own layout (sub tabs on a desktop).
        draw_controls_tab(menu::kDesktop);
    } else if (tab.catalog >= 0) {
        // Any other catalog tab: its sections.
        draw_tab(static_cast<menu::Tab>(tab.catalog), menu::kDesktop);
    } else {
        // A mod's tab: its items.
        draw_mod_menu(tab.mod);
    }
}

// Fades the rows at [rows_a, rows_b] into the window's ground at their top and foot, while there
// are more rows that way.
void rows_edge_fades(ImVec2 rows_a, ImVec2 rows_b) {
    // Rows under the window's edges fade into its ground rather than being cut, while
    // there is more of them that way.
    ImDrawList* rows_list = ImGui::GetWindowDrawList();
    // The fades are 44 dp high, across the rows less the card's insets.
    const float fade_h = dp(44.0f);
    const float x0 = rows_a.x + dp(16.0f);
    const float x1 = rows_b.x - dp(8.0f);
    const float top_y = rows_a.y;
    const float foot_y = rows_b.y;

    // Rows scrolled above the top fade in under it.
    if (ImGui::GetScrollY() > 0.5f) {
        const ImU32 c = ui().panel;
        const ImU32 none = ui_colors::fade(c, 0.0f);

        rows_list->AddRectFilledMultiColor(
            ImVec2(x0, top_y), ImVec2(x1, top_y + fade_h), c, c, none, none
        );
    }

    // More rows under the foot fade out over it.
    if (ImGui::GetScrollY() < ImGui::GetScrollMaxY() - 0.5f) {
        const ImU32 c = ui().panel;
        const ImU32 none = ui_colors::fade(c, 0.0f);

        rows_list->AddRectFilledMultiColor(
            ImVec2(x0, foot_y - fade_h), ImVec2(x1, foot_y), none, none, c, c
        );
    }
}

// Where the menu's window is: its top left and its size.
struct WindowBox {
    ImVec2 at;     // Its top left.
    float width;   // Its width.
    float height;  // Its height.
};

// Draws the inside of the menu's window `box`, faded in by `ease`: its panel, the open tab's rows
// `tab`, one of `tab_total`, in a scrolled child.
void window_contents(const WindowBox& box, float ease, const BarTab& tab, int tab_total) {
    const ImVec2 at = box.at;
    const float width = box.width;
    const float height = box.height;
    ImDrawList* list = ImGui::GetWindowDrawList();
    const ImVec2 b(at.x + width, at.y + height);

    // A dark plate, a little of the background through it, with cut corners, a thin edge, brackets
    // at the two square corners and the cut ones lit.
    const float cut = dp(22.0f);
    const float arm = dp(26.0f);
    const float thick = dp(3.0f);

    cut_fill(list, at, b, ui_colors::fade(ui().panel, 0.9f), cut);
    cut_frame(list, at, b, ui().line_strong, cut, 1.0f);
    list->AddLine(ImVec2(at.x, at.y + cut), ImVec2(at.x + cut, at.y), ui().amber, thick);
    list->AddLine(ImVec2(b.x, b.y - cut), ImVec2(b.x - cut, b.y), ui().amber, thick);
    list->AddRectFilled(ImVec2(b.x - arm, at.y), ImVec2(b.x, at.y + thick), ui().brand);
    list->AddRectFilled(ImVec2(b.x - thick, at.y), ImVec2(b.x, at.y + arm), ui().brand);
    list->AddRectFilled(ImVec2(at.x, b.y - thick), ImVec2(at.x + arm, b.y), ui().brand);
    list->AddRectFilled(ImVec2(at.x, b.y - arm), ImVec2(at.x + thick, b.y), ui().brand);
    const float rows_w = width;
    MenuMotion& m = s.menu_motion;
    const float page = page_turn();
    // The rows stop short of the window's top and foot, so none reach its rounded corners.
    const float inset = dp(10.0f);
    const ImVec2 rows_at(at.x + dp(48.0f) * m.page_from * (1.0f - page), at.y + inset);
    const float rows_h = height - inset * 2.0f;

    ease_rows_scroll(at, ImVec2(at.x + rows_w, b.y));
    ImGui::SetCursorScreenPos(rows_at);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ease * page);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(dp(24.0f), dp(6.0f)));

    // The rows scroll in a child window of their own, the scroll eased above.
    if (ImGui::BeginChild(
            "rows",
            ImVec2(rows_w, rows_h),
            ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened,
            ImGuiWindowFlags_NoScrollWithMouse
        )) {
        m.rows_window = ImGui::GetCurrentWindow()->ID;  // its scroll, eased next frame
        page_rows(tab, tab_total);
        ImGui::Dummy(ImVec2(0.0f, dp(20.0f)));
        s.menu_focus_first = false;
        s.menu_focus = false;
        rows_edge_fades(rows_at, ImVec2(rows_at.x + rows_w, rows_at.y + rows_h));
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

// Draws the menu's window right of its column `rail`, faded in by `ease`: the open tab `tab`, one
// of `tab_total`, and the help panel in the right corner. A window too short for a row or two is
// not drawn.
void draw_window(const Rail& rail, float ease, const BarTab& tab, int tab_total) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float gap = dp(18.0f);
    const float left = rail.right + gap;
    const float room = viewport->Pos.x + viewport->Size.x - dp(28.0f) - left;
    // The help panel takes 38 % of the room, 270 to 460 dp; with less than 640 dp there is none.
    const float help_w =
        room < dp(640.0f) ? 0.0f : std::clamp(room * 0.38f, dp(270.0f), dp(460.0f));
    // The rows take the rest, at most 820 dp, so that a wide screen shows more of the picture.
    const float width = std::min(room - (help_w > 0.0f ? help_w + gap : 0.0f), dp(820.0f));
    const float top = rail.top;
    const float height = std::floor(rail.foot - top);

    // A window too short for a row or two is not drawn.
    if (height < dp(120.0f)) {
        return;
    }

    // It comes 24 dp from the left as it opens.
    const ImVec2 at(left - dp(24.0f) * (1.0f - ease), top);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::SetNextWindowBgAlpha(0.0f);

    // A new page takes the keyboard's and the controller's focus.
    if (s.menu_focus) {
        ImGui::SetNextWindowFocus();
    }

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ease);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, dp(5.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImGui::ColorConvertU32ToFloat4(ui().line_strong));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));  // the rows draw their own
    ImGui::PushFont(menu_fonts.body);

    // The window: the open tab's rows.
    if (ImGui::Begin(
            "DeadRAC menu",
            nullptr,
            kFixed | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
        )) {
        window_contents({.at = at, .width = width, .height = height}, ease, tab, tab_total);
    }

    ImGui::End();

    // The help panel in the right corner, at most 300 dp high, in a window that takes no presses.
    if (help_w > 0.0f) {
        const float help_h = std::floor(std::min(height, dp(300.0f)));
        const float right = viewport->Pos.x + viewport->Size.x - dp(28.0f);
        const ImVec2 help_at(right - help_w + dp(24.0f) * (1.0f - ease), rail.foot - help_h);

        ImGui::SetNextWindowPos(help_at);
        ImGui::SetNextWindowSize(ImVec2(std::ceil(help_w) + 1.0f, help_h + 1.0f));
        ImGui::SetNextWindowBgAlpha(0.0f);

        // Its own window, for the fade and the clip.
        if (ImGui::Begin(
                "DeadRAC menu help",
                nullptr,
                kFixed | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing
            )) {
            help_pane(
                help_at, ImVec2(help_at.x + help_w, help_at.y + help_h), tab.mod >= 0, tab.chip
            );
        }

        ImGui::End();
    }

    ImGui::PopFont();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(6);
}

}  // namespace

void menu_window(const Shown& shown) {
    const bool was_out = s.menu_at > 0.0f;

    s.menu_at = slide(s.menu_at, s.menu_open);

    // A menu fully shut draws nothing.
    if (s.menu_at <= 0.0f) {
        // Once, as it shuts. The overlay also draws while the menu is shut (a notification is up),
        // and holding back every frame then ate the game's presses.
        if (was_out) {
            menu_closed();
        }

        return;
    }

    // The desktop's rows are 42 dp high.
    s.menu_row_height = 42.0f;
    const float ease = ease_out(s.menu_at);
    const ImGuiViewport* viewport = ImGui::GetMainViewport();

    game_backdrop(viewport, shown, ease);
    version_corner(viewport, ease);
    hints(viewport, ease);

    std::vector<BarTab> tabs = bar_tabs();

    // With no tab to show there is no menu to draw.
    if (tabs.empty()) {
        return;
    }

    const int tab_count = static_cast<int>(tabs.size());  // the bar's tabs, before its buttons

    tabs.push_back({menu::entry(menu::Id::Quit).label, -1, -1, kQuitPage});
    tabs.push_back({"Resume", -1, -1, kResumePage});
    open_asked_tab(tabs);
    settle_tab(static_cast<int>(tabs.size()), tab_count);
    const int switch_by = menu_presses();
    const Rail rail = draw_rail(ease, tabs, tab_count);

    // A tab step wraps round the bar, its buttons included, and focuses the new page.
    if (switch_by != 0) {
        s.menu_tab = (s.menu_tab + switch_by + static_cast<int>(tabs.size()))
                     % static_cast<int>(tabs.size());
        s.menu_hover = -1;
        s.menu_focus = true;
    }

    const BarTab& tab = tabs[static_cast<std::size_t>(s.menu_tab)];

    draw_window(rail, ease, tab, static_cast<int>(tabs.size()));
}

void open_menu_tab(menu::Tab tab) {
    const auto tabs = bar_tabs();
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        if (tabs[i].catalog == static_cast<int>(tab)) {
            s.menu_tab = static_cast<int>(i);
        }
    }
}

void open_chat_controls() {
    const auto tabs = bar_tabs();
    for (std::size_t i = 0; i < tabs.size(); ++i) {
        if (tabs[i].catalog == static_cast<int>(menu::Tab::Controls)) {
            s.menu_tab = static_cast<int>(i);
            s.controls_sub_tab = 2;
            return;
        }
    }
}

}  // namespace deadrac::frontend::debug_overlay
