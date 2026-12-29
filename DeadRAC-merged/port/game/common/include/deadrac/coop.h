/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Online co-op in lockstep (program/coop.cpp): two copies of the game run the same ticks and swap only
 * their players' pads. The host's player is port 0, the friend's port 1, on both PCs. */
#ifndef OPENRAC_COOP_H
#define OPENRAC_COOP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Whether this run is an online co-op game (true from before the window opens to the end). */
int deadrac_coop_on(void);
/* The port of the player at this PC: 0 the host, 1 the friend. */
int deadrac_coop_local_port(void);
/* The agreed pad report of `port` for this tick (18 bytes as scePad2Read gives them). Returns 0, and
 * leaves `out`, when this run is not online. */
int deadrac_coop_pad(int port, uint8_t out[18]);

/* The game copied its picture into its memory at `at` (a pause menu's backdrop). The two PCs show
 * different players, so those bytes differ and are left out of the comparison of the two games. */
void deadrac_coop_picture_read(uint32_t at, uint32_t bytes);

/* Opens the port's menu at the next picture: at its settings, or at its Co-op tab, already hosting for
 * OPENRAC_COOP_MENU_HOST (debug/menu_coop.cpp). */
enum { OPENRAC_COOP_MENU_SETTINGS = 1, OPENRAC_COOP_MENU_HOST = 2, OPENRAC_COOP_MENU_JOIN = 3 };
void deadrac_coop_menu(int what);

/* Enhanced graphics for the game's own menu (debug/menu_coop.cpp): whether they are drawn now, whether
 * switching them on needs the game started again, and the switch, which does that by itself. */
int deadrac_enhanced_on(void);
/* "Enhanced sound" (settings.h): whether it is on, and its switch. */
int deadrac_enhanced_sound(void);
void deadrac_enhanced_sound_switch(void);
int deadrac_enhanced_needs_restart(void);
void deadrac_enhanced_switch(void);

#ifdef __cplusplus
}
#endif
#endif
