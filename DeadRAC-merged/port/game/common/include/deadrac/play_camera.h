/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Where the game's play camera, the one behind a player, last put its eye. A picture drawn from
 * there is the play camera's; an arrival's or a scene's camera stands elsewhere. Written by a game's
 * host C (Deadlocked: game/rac4-ntsc/host/camera.c), read by program/control.cpp. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define OPENRAC_PLAY_EYES 4 /* the last calls kept: a split screen has a camera for each player */

extern float deadrac_play_eye[OPENRAC_PLAY_EYES][3];
extern unsigned deadrac_play_eye_count; /* eyes written since the start */

#ifdef __cplusplus
}
#endif
