// SPDX-License-Identifier: GPL-3.0-or-later
//
// The menu's Co-op tab: hosts or joins an online co-op game (program/coop_start.h). The game's own menus
// open it too, through openrac_coop_menu.

#include <SDL3/SDL.h>
#include <imgui.h>

#include <array>
#include <atomic>
#include <string>

#include "debug/menu_ui.h"
#include "debug/overlay.h"
#include "openrac/coop.h"
#include "program/coop_start.h"
#include "program/restart.h"
#include "renderer/gl/gl.h"
#include "settings.h"

namespace openrac::frontend::debug_overlay {

namespace {

namespace start = program::coop_start;

// What the game's own menu asked for (openrac_coop_menu), until the next frame.
std::atomic<int> g_asked{0};

// The game's menu asked for the enhanced graphics to be switched, until the next frame.
std::atomic<bool> g_switch_enhanced{false};
std::atomic<bool> g_switch_sound{false};

std::array<char, 80> g_address{};
std::array<char, 16> g_code{};

void field(const char* label, const char* hint, char* text, std::size_t size) {
    menu_note(label);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    ImGui::PushID(label);
    ImGui::InputTextWithHint("##field", hint, text, size);
    ImGui::PopID();
    ImGui::Dummy(ImVec2(0.0f, dp(6.0f)));
}

// Connected: this copy closes and leaves the screen to the co-op game, menu open or not.
void close_when_connected() {
    static bool closing = false;
    if (!closing && start::poll().stage == start::Stage::Connected) {
        closing = true;
        SDL_Event quit;
        SDL_zero(quit);
        quit.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&quit);
    }
}

std::string plain(const std::string& address) {
    return address.substr(0, address.find(' '));
}

void waiting_rows(const start::Status& now) {
    if (now.hosting) {
        menu_note(("Join code:  " + now.code).c_str(), ui().amber);
        for (const std::string& address : start::addresses()) {
            menu_note(("Your address:  " + address).c_str(), ui().text);
        }
        menu_note("Send your friend the code and an address. They pick JOIN ONLINE CO-OP and type both in. "
                  "Playing over the internet: use Tailscale on both PCs, or forward UDP port 27465 to this PC and "
                  "give them your public address.");
        if (!start::addresses().empty() && menu_button("Copy code and address")) {
            ImGui::SetClipboardText(("Join my Deadlocked co-op game. Address: " + plain(start::addresses().front())
                                     + "  Join code: " + now.code).c_str());
        }
        ImGui::Dummy(ImVec2(0.0f, dp(8.0f)));
    }
    menu_note(now.stage == start::Stage::Connected ? "Connected. The co-op game is opening." : now.line.c_str(),
              ui().text);
    if (now.stage == start::Stage::Waiting && menu_button("Cancel")) {
        start::cancel();
    }
}

}  // namespace

void coop_panel() {
    if (openrac_coop_on() != 0) {
        menu_note(openrac_coop_local_port() == 0 ? "You are playing online as player 1, the host."
                                                 : "You are playing online as player 2.");
        return;
    }

    close_when_connected();  // the menu pauses the game, and coop_menu_frame with it
    const start::Status now = start::poll();
    if (now.stage == start::Stage::Waiting || now.stage == start::Stage::Connected) {
        waiting_rows(now);
        return;
    }
    if (now.stage == start::Stage::Failed) {
        menu_note(("It did not work: " + now.line).c_str(), ui().amber);
    }

    menu_note("Play the campaign with a friend, each on your own PC with the whole screen. Both need the same version "
              "of the game. The game starts again for it; co-op has saves of its own.");
    if (menu_button("Host a game")) {
        start::host();
    }
    ImGui::Dummy(ImVec2(0.0f, dp(14.0f)));
    field("Your friend's address", "100.x.x.x", g_address.data(), g_address.size());
    field("Join code", "123456", g_code.data(), g_code.size());
    if (menu_button("Join a game")) {
        start::join(g_address.data(), g_code.data());
    }
}

void switch_enhanced() {
    auto& set = settings::get();

    // Drawn with Vulkan from the start: the picture changes at once.
    if (gl::enhanced_rendering_available()) {
        set.enhanced_graphics = !set.enhanced_graphics;
        settings::save();
        s.settings_changed = true;
        return;
    }

    set.enhanced_rendering = true;
    set.enhanced_graphics = true;
    settings::save();
    if (openrac_coop_on() == 0) {
        program::restart_game();
    }
}

void coop_menu_frame() {
    close_when_connected();
    if (g_switch_enhanced.exchange(false)) {
        switch_enhanced();
    }

    if (g_switch_sound.exchange(false)) {
        settings::get().enhanced_sound = !settings::get().enhanced_sound;
        settings::save();
        s.settings_changed = true;
    }

    const int asked = g_asked.exchange(0);
    if (asked == 0) {
        return;
    }
    open_menu_tab(asked == OPENRAC_COOP_MENU_SETTINGS ? menu::Tab::Graphics : menu::Tab::Multiplayer);
    set_menu(true);
    if (asked == OPENRAC_COOP_MENU_HOST && openrac_coop_on() == 0) {
        start::host();
    }
}

void coop_menu_ask_sound() {
    g_switch_sound = true;
}

void coop_menu_ask(int what) {
    g_asked = what;
}

}  // namespace openrac::frontend::debug_overlay

extern "C" int openrac_enhanced_on(void) {
    return openrac::gl::enhanced_rendering_available() && openrac::settings::get().enhanced_graphics ? 1 : 0;
}

extern "C" int openrac_enhanced_needs_restart(void) {
    return openrac::gl::enhanced_rendering_available() ? 0 : 1;
}

extern "C" void openrac_enhanced_switch(void) {
    openrac::frontend::debug_overlay::g_switch_enhanced = true;
}

extern "C" void openrac_coop_menu(int what) {
    openrac::frontend::debug_overlay::coop_menu_ask(what);
}

extern "C" int openrac_enhanced_sound(void) {
    return openrac::settings::get().enhanced_sound ? 1 : 0;
}

extern "C" void openrac_enhanced_sound_switch(void) {
    openrac::frontend::debug_overlay::coop_menu_ask_sound();
}
