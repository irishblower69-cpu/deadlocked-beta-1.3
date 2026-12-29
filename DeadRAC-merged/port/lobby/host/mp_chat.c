/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Joins the shared chat (lib/mp_talk.c) to this game's link: this player's card, the lobby's roster,
 * its rooms, chat and private messages. The server lets a player see others, chat and answer
 * invitations only once the card is there. Voices, the marks and the chat during a match are not
 * here. */
#include <stdio.h>
#include <string.h>

#include "lib/mp_talk.h"
#include "lib/mp_text.h"
#include "mp_match.h"
#include "mp_net.h"
#include "mp_parts.h"
#include "deadrac/game_host.h"
#include "deadrac/host_env.h"
#include "deadrac/mp_server.h"
#include "deadrac/net_wire.h"
#include "rac4_game.h"

#define TEAMS 10

/* Multiplayer's maps; the split screen's programs follow twenty further on. */
#define MAP_FIRST 41
#define MAP_LAST 74

static struct {
    int parted; /* the client knows this part */
    int up;     /* a login's chat is open */
    unsigned logins;
    int32_t account; /* whose lines and mutes are kept */
} t;

static void talk_state(mp_talk_state* at) {
    const struct mp_client* c = rac4_mp_client();

    *at = (mp_talk_state){.locals = 1};

    if (c == NULL) {
        return;
    }

    const int level = GREF(int32_t, CURRENT_LEVEL);
    const int map = level >= MAP_FIRST && level <= MAP_LAST && rac4_in_level();
    /* The server's word for it (room.started) is the host's alone. */
    const int started = c->room.in && (c->room.started || rac4_mp_match_phase() >= MATCH_STARTING);

    *at = (mp_talk_state){
        .ready = c->phase == MP_READY && c->resume.until == 0,
        .extended = (c->offer & OFFER_CHAT) != 0,
        .rooms = (c->offer & OFFER_CHAT) != 0 && (c->offer & OFFER_ROOMS) != 0,
        .session = c->session,
        .in_room = c->room.in,
        .started = started,
        .loading = started && !map,
        .host = c->room.host,
        .menu = level == 0,
        .map = map,
        .locals = c->locals,
        .quick = MP_QUICK_LOBBY,
    };
}

static void talk_out(int packet, const uint8_t* body, size_t size) {
    struct mp_client* c = rac4_mp_client();

    if (c != NULL) {
        mp_client_packet(c, packet, body, size);
    }
}

static int logging(void) {
    return deadrac_env_string("OPENRAC_RAC4_NET_LOG") != NULL;
}

static void talk_line(const char* event, int32_t session, int value) {
    fprintf(stderr, "[info] rac4: chat %s session=%d value=%d\n", event, session, value);
}

static int talk_member(int index, mp_talk_member* out) {
    const struct mp_client* c = rac4_mp_client();

    if (c == NULL || index < 0 || index >= c->room.count) {
        return 0;
    }

    const struct mp_member* m = &c->room.member[index];

    *out = (mp_talk_member){.session = m->session, .client = m->client, .name = m->name};

    return 1;
}

static int talk_blocked(int32_t session, uint64_t account) {
    (void)account;
    return deadrac_staff_blocked(session);
}

static const mp_talk_game GAME = {
    .teams = TEAMS,
    .version = MP_VERSION,
    .target = "Other",
    .state = talk_state,
    .now = deadrac_net_ms,
    .send = talk_out,
    .logging = logging,
    .log = talk_line,
    .member = talk_member,
    .blocked = talk_blocked,
    .silenced = deadrac_staff_blocked,
    .delivered = deadrac_staff_delivered,
    .replayed = deadrac_staff_replayed,
};

/* The login went through. Its first packets come in the same read. */
static void begin(const struct mp_client* c) {
    if (t.up) {
        return;
    }

    /* A lost link keeps what was said; somebody else on this console does not see it. */
    if (t.logins++ != 0 && c->account != t.account) {
        mp_talk_logout();
    }

    t.account = c->account;
    t.up = 1;
    mp_talk_open();
}

static int packet(void* user, int kind, deadrac_net_reader body) {
    const struct mp_client* c = rac4_mp_client();

    (void)user;

    if (c != NULL && c->phase == MP_READY) {
        begin(c);
    }

    switch (kind) {
        case PACKET_CHAT:
        case PACKET_CHAT2:
        case PACKET_CARD:
        case PACKET_ROSTER:
        case PACKET_VOICE_ROSTER:
        case PACKET_WHISPER:
        case PACKET_ROOMS:
            mp_talk_receive(kind, body);
            return 1;
        default:
            return 0;
    }
}

void rac4_talk_open(void) {
    static const struct rac4_mp_part part = {.packet = packet};

    if (!t.parted) {
        t.parted = rac4_mp_part(&part);
    }

    mp_talk_use(&GAME);
}

void rac4_talk_tick(void) {
    const struct mp_client* c = rac4_mp_client();

    /* The stream is closed between attempts to recover the same seat. */
    if (c == NULL || (c->phase == MP_CLOSED && c->resume.until == 0)) {
        rac4_talk_close();
        return;
    }

    /* While the seat is being asked back, what was said stays. */
    if (c->phase == MP_READY) {
        begin(c);
        mp_talk_tick();
        deadrac_online.staging = c->room.in && !deadrac_online.match;
    }
}

void rac4_talk_close(void) {
    if (t.up) {
        t.up = 0;
        mp_talk_close();
    }
}
