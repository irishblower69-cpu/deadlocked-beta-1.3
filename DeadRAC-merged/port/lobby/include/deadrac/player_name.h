/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The name a player without an account goes by on servers, kept in a text file on this PC. A server
 * writes "Guest" before it. */
#ifndef OPENRAC_PLAYER_NAME_H
#define OPENRAC_PLAYER_NAME_H

/* A server cuts a guest's name here. */
#define OPENRAC_PLAYER_NAME_MOST 10

#ifdef __cplusplus
extern "C" {
#endif

/* The name, "" when none was chosen. */
const char* deadrac_player_name(void);

/* Takes a name of plain letters, numbers and signs, without the spaces around it; "" gives it up.
 * Returns 0 for one that no server takes. It holds until the game ends even if it cannot be saved. */
int deadrac_player_name_set(const char* text);

#ifdef __cplusplus
}
#endif

#endif /* OPENRAC_PLAYER_NAME_H */
