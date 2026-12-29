// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Photo mode's prints: the pictures its preview and gallery show (the last photo, the one in
// view, the one before it), each a texture in a numbered slot, with renderer/gl/gl.h's calls so
// they work on an OpenGL window and on the Vulkan renderer's alike. Made at the first use and
// freed by release(), while the context is current.

#pragma once

#include <cstdint>
#include <span>

namespace deadrac::renderer::ui::photo_prints {

// The numbered slots, one per print the preview and gallery show.
inline constexpr int kSlots = 4;
// The slot of the desktop menu's background picture (debug/menu_window.cpp).
inline constexpr int kMenuBackground = 3;

// Puts an RGBA picture, its top row first, in `slot` (0 to kSlots - 1), with mipmaps so it
// shrinks smoothly. Its texture, whose first row is the picture's top; 0 when it is empty.
unsigned put(int slot, int width, int height, std::span<const std::uint8_t> rgba);

// The texture now in `slot`; 0 when it is empty or freed.
unsigned get(int slot);

// Frees the slots' textures (the context is current).
void release();

}  // namespace deadrac::renderer::ui::photo_prints
