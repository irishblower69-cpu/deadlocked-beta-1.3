/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the online match (mp_net.c, mp_match.c, mp_probe.c) asks of the port's other parts: the
 * chat, the spectators and the lobby's screens. mp_parts.c answers for those that are not there. */
#ifndef OPENRAC_RAC4_MP_PARTS_H
#define OPENRAC_RAC4_MP_PARTS_H

#include <stdint.h>

#include "deadrac/guest.h"

/* The bytes of the rules (net_game_settings, 0x001737E8) that the match's own files read. */
#define RULE_KILLS 0x19
#define RULE_TEAMS 0x22

void rac4_talk_open(void);
void rac4_talk_tick(void);
void rac4_talk_close(void);
/* The slot whose view player `local` has, -1 for none. */
int rac4_watched(int local);
/* Whether a mode is played in teams under `rules`. */
int rac4_front_teams(int mode, const uint8_t* rules);
void rac4_front_link_opening(void);

#endif
