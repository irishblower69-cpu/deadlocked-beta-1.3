// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The folder the port keeps its caches in, between runs: what the graphics drivers made of its
// shaders (the Vulkan backend's pipelines and SPIR-V, OpenGL's program binaries). Nothing in it is
// needed: a cache that is gone is made again.

#pragma once

#include <filesystem>

namespace deadrac {

// The system's folder for a program's caches, with deadrac in it: ~/Library/Caches/OpenRAC on
// macOS, $HOME/cache on Android (the app's cache folder), else $XDG_CACHE_HOME/deadrac, or
// .cache/deadrac in the user's home (%USERPROFILE% on Windows). Not made here.
std::filesystem::path cache_folder();

// Makes cache_folder() return `folder` from now on (the game's own, beside its data), unless
// XDG_CACHE_HOME is set. Called once at the start, before anything reads a cache.
void use_cache_folder(const std::filesystem::path& folder);

}  // namespace deadrac
