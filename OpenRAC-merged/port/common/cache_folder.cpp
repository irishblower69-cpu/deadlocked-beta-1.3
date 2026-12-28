// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The cache folder of cache_folder.h: each system's place for it, from the environment.

#include "common/cache_folder.h"

#include <optional>
#include <string>

#include "common/env.h"

namespace openrac {

namespace {

// The folder the program chose (use_cache_folder), empty for the system's place.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): set once at the start
std::filesystem::path g_chosen;

}  // namespace

void use_cache_folder(const std::filesystem::path& folder) {
    g_chosen = folder;
}

std::filesystem::path cache_folder() {
    // The program's own folder, unless a test names one.
    if (!g_chosen.empty() && !env::system_variable("XDG_CACHE_HOME").has_value()) {
        return g_chosen;
    }

#if defined(__APPLE__)
    const std::string home = env::system_variable("HOME").value_or(".");

    return std::filesystem::path(home) / "Library/Caches/OpenRAC";
#elif defined(__ANDROID__)
    const std::string home = env::system_variable("HOME").value_or(".");

    return std::filesystem::path(home) / "cache";
#else
    // XDG_CACHE_HOME, when set to something, is where the user wants caches on Linux.
    if (const std::optional<std::string> xdg = env::system_variable("XDG_CACHE_HOME");
        xdg.has_value() && !xdg->empty()) {
        return std::filesystem::path(*xdg) / "openrac";
    }

    std::optional<std::string> home = env::system_variable("USERPROFILE");

    // USERPROFILE is the home on Windows; elsewhere it is unset and HOME is used.
    if (!home.has_value() || home->empty()) {
        home = env::system_variable("HOME");
    }

    return std::filesystem::path(home.value_or(".")) / ".cache/openrac";
#endif
}

}  // namespace openrac
