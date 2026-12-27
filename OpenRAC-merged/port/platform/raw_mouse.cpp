// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// raw_mouse.h where SDL's captured motion is already the device's: nothing to read.

#include "platform/raw_mouse.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace openrac::platform::raw_mouse {

bool start() {
    return false;
}

bool active() {
    return false;
}

void take(float& dx, float& dy) {
    dx = 0.0f;
    dy = 0.0f;
}

unsigned held_buttons() {
#if defined(_WIN32)
    const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
    // These name the physical buttons: a left-handed mouse has left and right swapped.
    const bool swapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;

    return (down(swapped ? VK_RBUTTON : VK_LBUTTON) ? 1u : 0u) | (down(VK_MBUTTON) ? 2u : 0u)
           | (down(swapped ? VK_LBUTTON : VK_RBUTTON) ? 4u : 0u) | (down(VK_XBUTTON1) ? 8u : 0u)
           | (down(VK_XBUTTON2) ? 16u : 0u);
#else
    return 0;
#endif
}

}  // namespace openrac::platform::raw_mouse
