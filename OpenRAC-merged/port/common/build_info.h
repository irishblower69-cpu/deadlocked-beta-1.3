// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// What this build of the port is: OpenRAC's version (the launcher's, launcher/src-tauri/
// tauri.conf.json) and the checkout's commit. Written at each build by cmake/BuildInfo.cmake.

#pragma once

namespace openrac::build_info {

// "0.7.0".
const char* version();
// "f3df7852" with "-dirty" when the checkout had changes; "unknown" outside a git checkout.
const char* commit();
// A hash of the sources that decide how Deadlocked plays: two copies in one online co-op game must
// have the same. A checkout's commit would not do: two repositories can hold the same sources.
const char* game_sources();

}  // namespace openrac::build_info
