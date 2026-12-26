/* Turns each gain of a number in the game's memory into TIMES the gain, for the mods beside this file.
 * A loss (a purchase, a new level) and the first look are left as they are. */
#ifndef GAINS_H
#define GAINS_H

#include "rac4/mod_api.h"

typedef struct Gain {
    int known;
    int32_t last;
} Gain;

/* `biggest`: a larger jump in one tick is a loaded save, not a gain. `limit`: never above it. */
static void multiply_gain(const Rac4HostApi* api, Gain* g, uint32_t address, int times, int32_t biggest,
                          int32_t limit) {
    int32_t now;

    if (!api->read_guest(address, &now, sizeof now)) {
        return;
    }
    if (g->known && now > g->last && now - g->last <= biggest && now < limit) {
        const int64_t more = (int64_t)g->last + (int64_t)(now - g->last) * times;

        now = more > limit ? limit : (int32_t)more;
        api->write_guest(address, &now, sizeof now);
    }
    g->last = now;
    g->known = 1;
}

#endif
