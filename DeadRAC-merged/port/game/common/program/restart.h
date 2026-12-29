// SPDX-License-Identifier: GPL-3.0-or-later
//
// Starts the game again with the same command line, then closes this one: for a setting that is read
// only at the start (Enhanced graphics).

#pragma once

namespace deadrac::program {

// False when the new one could not be started; this one then goes on.
bool restart_game();

}  // namespace deadrac::program
