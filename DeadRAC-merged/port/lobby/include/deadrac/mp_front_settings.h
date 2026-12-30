/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The online settings of the front end, the same for every game. Call on the game thread. */
#ifndef OPENRAC_MP_FRONT_SETTINGS_H
#define OPENRAC_MP_FRONT_SETTINGS_H

#include "mpui/front/contract.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Publishes the online settings shared with the in-game Multiplayer tab. */
void deadrac_front_fill_settings(deadrac_front_state* state);

/* Applies a setting. Returns 1 for its commands, a disabled row's included, and -1 for a name that
 * servers do not take. */
int deadrac_front_settings_command(const deadrac_front_command* command);

#ifdef __cplusplus
}
#endif

#endif
