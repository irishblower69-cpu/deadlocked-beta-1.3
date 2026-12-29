/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The hub beside a game: the player's sign-in there, its list of game servers, the results it
 * keeps and the ladder over them. A link of its own, which a slow hub never makes the game wait
 * for: connecting is a thread's, everything else is the game thread's. Up Your Arsenal's own copy
 * is in mp_link.c, mp_packets.c, mp_stats.c and mp_front_records.c. */
#ifndef OPENRAC_MP_HUB_H
#define OPENRAC_MP_HUB_H

#include <stddef.h>
#include <stdint.h>

#include "deadrac/mp_front.h"
#include "deadrac/net_frame.h"

enum deadrac_hub_state {
    OPENRAC_HUB_OFF,
    OPENRAC_HUB_CONNECTING,
    OPENRAC_HUB_SIGNING_IN,
    OPENRAC_HUB_READY,
    OPENRAC_HUB_DIRECT, /* the address is a game server's */
    OPENRAC_HUB_LOST,   /* tried again by itself */
    OPENRAC_HUB_REFUSED /* not tried again until opened again */
};

/* What a HELLO says about the game. The strings are kept, not copied. */
typedef struct {
    const char* version; /* the online version, "rac4-60-1" */
    const char* family;  /* the games kept together */
    int region;          /* 1 PAL, 2 NTSC-U */
    int players;         /* the most of a room */
} deadrac_hub_game;

/* A game server the hub lists. */
typedef struct {
    int32_t id;
    char host[254];
    int port, players, games, capacity, modes, flags, admins; /* games -1: it did not say */
    char name[64], region[32], about[200];
} deadrac_hub_server;

/* Signs in at `address` (host:port, 7177 without a port) under `name`. Returns 0 for a bad
 * address, or a game with mods that change play. */
int deadrac_hub_open(const char* address, const char* name, const deadrac_hub_game* game);
void deadrac_hub_close(void);
/* Each frame. */
void deadrac_hub_tick(void);
enum deadrac_hub_state deadrac_hub_state(void);
/* The account there, 0 for a guest or none. */
int32_t deadrac_hub_account(void);
/* Why it refused, an enum deadrac_net_error, and in its words, "" for none. */
int deadrac_hub_reason(const char** words);
/* Whether its first servers may still come: it is not signed in, or was a moment ago. */
int deadrac_hub_waits(void);
const deadrac_hub_server* deadrac_hub_servers(int* count);
/* Whether the hub keeps a ladder over signed results. */
int deadrac_hub_index(void);
/* Passes on a result a game server signed. */
void deadrac_hub_result(deadrac_net_reader signed_result);

/* ---- The ladder (mp_ladder.c) ---- */

/* Who is asked, set each frame. */
typedef struct {
    int (*send)(int packet, const uint8_t* body, size_t size); /* NULL: nobody */
    int32_t account;
    const char* family;
} deadrac_ladder_source;

/* The hub as such a source; its send is NULL without a ladder or an account. */
deadrac_ladder_source deadrac_hub_ladder(void);
void deadrac_ladder_use(const deadrac_ladder_source* source);
/* A PACKET_STATS of that source, and its refusal of the last question. */
void deadrac_ladder_packet(deadrac_net_reader body);
void deadrac_ladder_refused(void);
/* DO_RANKS, and OPENED and REFRESH of the statistics. Others are left alone. */
void deadrac_ladder_command(const deadrac_front_command* command);
/* A game ended: what is shown is asked for again. */
void deadrac_ladder_changed(void);
/* Asks what is due and fills the statistics and the rankings. */
void deadrac_ladder_fill(deadrac_front_state* state);

#endif
