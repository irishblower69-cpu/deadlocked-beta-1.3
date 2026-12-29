/* SPDX-License-Identifier: GPL-3.0-or-later
 * The lobby's view of a campaign played together through it. Ours is played from the co-op menu
 * (online_coop), not from this lobby, so there never is such a room here. */
#ifndef OPENRAC_LOBBY_COOP_ONLINE_H
#define OPENRAC_LOBBY_COOP_ONLINE_H

struct coop_room {
    int in, playing, known;

    struct {
        int level;
    } plan;
};

void deadrac_frame_unclipped(int on);
int deadrac_game_player_input(int port, char* name, int size);

static inline struct coop_room* rac4_coop_room(void) {
    static struct coop_room none;

    return &none;
}

static inline void rac4_coop_online_open(void) {
}

static inline void rac4_coop_online_tick(void) {
}

static inline int rac4_coop_take_return(void) {
    return 0;
}

enum rac4_coop_trouble {
    RAC4_COOP_FINE,
    RAC4_COOP_REFUSED,
    RAC4_COOP_KICKED,
    RAC4_COOP_NO_START,
    RAC4_COOP_LINK_OVER,
    RAC4_COOP_UNLIKE,
    RAC4_COOP_CARD_ERROR
};

static inline enum rac4_coop_trouble rac4_coop_take_trouble(int* reason) {
    *reason = 0;

    return RAC4_COOP_FINE;
}

static inline void rac4_coop_room_leave(void) {
}

#endif
