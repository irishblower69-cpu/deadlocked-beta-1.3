/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See mp_parts.h. Also what rac4_game.h promises: the hero and the level, as the online files ask
 * for them. */
#include "mp_parts.h"

#include <stdio.h>
#include <string.h>

#include "mp_net.h"
#include "mp_wide.h"
#include "deadrac/game_host.h"
#include "rac4_game.h"

int rac4_level_known(int level) {
    return level > 0 && level < 75;
}

int rac4_in_level(void) {
    const int loaded = deadrac_game_loaded_overlay();

    return loaded > 0 && loaded != OPENRAC_OVERLAY_EXE
           && rac4_level_known(GREF(int32_t, CURRENT_LEVEL));
}

gaddr rac4_hero(void) {
    if (!rac4_in_level()) {
        return 0;
    }

    for (int slot = 0; slot < mp_wide_slots(); slot++) {
        const gaddr hero = mp_wide_hero(slot);

        if (hero != 0 && GREF(uint8_t, hero + HERO_LOCAL) != 0) {
            return hero;
        }
    }

    return mp_wide_hero(0);
}

/* The switch a pick of the quick select makes (func_00516C30). */
int deadrac_rac4_equip(int32_t item) {
    const gaddr hero = rac4_hero();

    if (hero == 0 || GREF(int32_t, hero + HERO_HELD) == item) {
        return 0;
    }

    GREF(int32_t, hero + HERO_ASKED_ITEM) = item;
    GREF(int32_t, hero + HERO_ASKED) = 1;

    return 1;
}

void rac4_talk_open(void) {
}

void rac4_talk_tick(void) {
}

void rac4_talk_close(void) {
}

int rac4_watched(int local) {
    for (int slot = 0, found = 0; rac4_in_level() && slot < mp_wide_slots(); slot++) {
        const gaddr hero = mp_wide_hero(slot);

        if (hero != 0 && GREF(uint8_t, hero + HERO_LOCAL) != 0 && found++ == local) {
            return slot;
        }
    }

    return -1;
}

/* A room of 16 or fewer: the game's own bytes name every slot. */
void mp_push_whole(uint8_t body[16]) {
    (void)body;
}

void mp_event_sender(uint8_t* event, int client) {
    /* 0x0053CB70 encodes a duration starting at bit 14, which the client's fifth bit takes on the
     * wire: the origin makes up for the tick lost. */
    uint32_t origin;

    memcpy(&origin, event + 4, sizeof origin);
    origin += event[1] >> 6 & 1u;
    memcpy(event + 4, &origin, sizeof origin);
    event[1] = (uint8_t)((event[1] & 0x83) | (client & 15) << 2);
}
