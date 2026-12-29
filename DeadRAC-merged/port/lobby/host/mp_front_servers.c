/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * SERVERS: those the hub lists (deadrac/mp_hub.h), those the player added by address and those whose
 * rules were accepted (common/lib/mp_known.c). Each is asked for its status over a connection of its
 * own (mp_status.c), one after another. Up Your Arsenal's mp_servers.c does the same. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lib/mp_known.h"
#include "lib/mp_status.h"
#include "mp_front_live.h"
#include "deadrac/data_file.h"
#include "deadrac/mp_hub.h"
#include "deadrac/net_frame.h"
#include "deadrac/net_wire.h"
#include "deadrac/social.h"

#define DEFAULT_PORT "7770"
#define HOST_CHARACTERS "0123456789abcdefghijklmnopqrstuvwxyz.:-_"
#define ASK_MS 5000
/* How old the numbers of the server the player is on get, while a page shows them. */
#define HERE_MS 15000
#define SERVERS 64
/* The stars of a player without an account: an address on each line. */
#define STARS_FILE "rac4-favourites.txt"
#define STARS 32
/* The flags of an answer. */
#define STATUS_VOICE 1
#define STATUS_RANKED 2
#define STATUS_LOCKED 4

struct server {
    char host[254];
    int port, own, hub;
    int asked; /* 1 while a question is due, 2 after it */
    int live;  /* 1 once it answered */
    int players, capacity, games, admins, flags, ping;
    char name[64], region[32], about[200];
};

static struct {
    struct server row[SERVERS];
    int count;
    deadrac_front_server shown[SERVERS];
    mp_status_job* job;
    int64_t asked;
} servers;

static struct {
    char row[STARS][262];
    int count;
    int loaded;
} stars;

static void load_stars(void) {
    char text[STARS * 262 + 1];

    if (stars.loaded) {
        return;
    }

    stars.loaded = 1;

    if (deadrac_data_file_read(STARS_FILE, text, sizeof text) < 0) {
        return;
    }

    for (const char* line = text; *line != 0 && stars.count < STARS;) {
        const size_t length = strcspn(line, "\r\n");

        if (length > 0 && length < sizeof stars.row[0]) {
            memcpy(stars.row[stars.count], line, length);
            stars.row[stars.count++][length] = 0;
        }

        line += length;
        line += strspn(line, "\r\n");
    }
}

static int find_star(const char* address) {
    load_stars();

    for (int n = 0; n < stars.count; n++) {
        if (strcmp(stars.row[n], address) == 0) {
            return n;
        }
    }

    return -1;
}

int rac4_front_star(const char* address, int on) {
    char text[STARS * 262 + 1];
    const int at = find_star(address);
    size_t used = 0;

    if (address[0] == 0 || (on && at < 0 && stars.count == STARS)) {
        return 0;
    }

    if (on && at < 0) {
        snprintf(stars.row[stars.count++], sizeof stars.row[0], "%s", address);
    } else if (!on && at >= 0) {
        stars.count--;
        memmove(stars.row[at], stars.row[at + 1], (size_t)(stars.count - at) * sizeof stars.row[0]);
    }

    text[0] = 0;

    for (int n = 0; n < stars.count; n++) {
        used += (size_t)snprintf(text + used, sizeof text - used, "%s\n", stars.row[n]);
    }

    return deadrac_data_file_write(STARS_FILE, text);
}

int rac4_front_split(const char* text, char host[254]) {
    char line[262], port[16] = DEFAULT_PORT;
    size_t length = 0;

    for (const char* at = text; *at != 0 && length + 1 < sizeof line; at++) {
        if (*at != ' ') {
            line[length++] = (char)(*at >= 'A' && *at <= 'Z' ? *at - 'A' + 'a' : *at);
        }
    }

    line[length] = 0;

    if (length == 0 || !deadrac_net_split_address(line, host, 254, port, sizeof port)
        || strspn(host, HOST_CHARACTERS) != strlen(host)) {
        return 0;
    }

    const int number = atoi(port);

    return number > 0 && number <= 65535 ? number : 0;
}

static void write_address(char out[262], const struct server* s) {
    snprintf(out, 262, strchr(s->host, ':') ? "[%s]:%d" : "%s:%d", s->host, s->port);
}

static uint64_t key_of(const struct server* s) {
    uint64_t hash = 0xCBF29CE484222325u;

    for (const char* at = s->host; *at != 0; at++) {
        hash = (hash ^ (uint8_t)*at) * 0x100000001B3u;
    }

    hash = (hash ^ (uint64_t)s->port) * 0x100000001B3u;

    return hash != 0 ? hash : 1;
}

static struct server* find(const char* host, int port) {
    for (int n = 0; n < servers.count; n++) {
        if (servers.row[n].port == port && strcmp(servers.row[n].host, host) == 0) {
            return &servers.row[n];
        }
    }

    return NULL;
}

static struct server* put(const char* host, int port, int own, const char* name) {
    struct server* s = find(host, port);

    if (s == NULL && servers.count < SERVERS) {
        s = &servers.row[servers.count++];
        *s = (struct server){
            .port = port, .asked = 1, .games = -1, .admins = -1, .ping = -1 /* asked at once */
        };
        snprintf(s->host, sizeof s->host, "%s", host);
        snprintf(s->name, sizeof s->name, "%s", name[0] != 0 ? name : host);
    }
    if (s != NULL) {
        s->own |= own;
    }

    return s;
}

/* The hub keeps counting its servers; how far one is, only the server itself can say. */
static void put_listed(const deadrac_hub_server* from) {
    struct server* s = put(from->host, from->port, 0, from->name);

    if (s == NULL) {
        return;
    }

    s->hub = s->live = 1;
    s->players = from->players;
    s->games = from->games;
    s->capacity = from->capacity;
    s->flags = from->flags;
    s->admins = from->capacity > 0 ? from->admins : -1;
    snprintf(s->region, sizeof s->region, "%s", from->region);
    snprintf(s->about, sizeof s->about, "%s", from->about);
}

/* Lists the servers. What is known of one that stays is kept. */
static void list(void) {
    static struct server old[SERVERS];
    const int before = servers.count;
    const char* named = rac4_front_hub_direct();
    char host[254];
    int count;

    memcpy(old, servers.row, sizeof old);
    servers.count = 0;

    if (named[0] != 0) {
        const int port = rac4_front_split(named, host);

        if (port != 0) {
            put(host, port, 0, "");
        }
    }

    const deadrac_hub_server* listed = deadrac_hub_servers(&count);

    for (int n = 0; n < count; n++) {
        put_listed(&listed[n]);
    }

    const mp_known_server* known = mp_known(&count);

    for (int n = 0; n < count; n++) {
        if (known[n].added || known[n].key[0] != 0) {
            put(known[n].host, known[n].port, known[n].added, known[n].name);
        }
    }

    for (int n = 0; n < before; n++) {
        struct server* s = find(old[n].host, old[n].port);

        if (s != NULL) {
            const struct server now = *s;

            *s = old[n];
            s->own = now.own;
            s->hub = now.hub;

            /* What the hub says is newer than the last answer; an older hub says less. */
            if (now.hub) {
                s->live = 1;
                s->players = now.players;
                s->games = now.capacity > 0 ? now.games : s->games;
                s->capacity = now.capacity > 0 ? now.capacity : s->capacity;
                s->flags = now.capacity > 0 ? now.flags : s->flags;
                s->admins = now.capacity > 0 ? now.admins : s->admins;
            }
        }
    }
}

/* Reads a server's answer (OpenRAC/Server README, "Server status"). */
static int read_answer(struct server* s, const mp_status_job* job) {
    deadrac_net_reader r = {job->reply, (size_t)job->size};
    struct server answer = *s;

    if (r.n < 2 || deadrac_net_read_u8(&r) != PACKET_STATUS
        || deadrac_net_read_u8(&r) != STATUS_BROWSER
        || !deadrac_net_read_field(&r, answer.name, sizeof answer.name)
        || !deadrac_net_read_field(&r, answer.region, sizeof answer.region) || r.n < 20) {
        return 0;
    }

    answer.players = deadrac_net_read_i32(&r);
    answer.games = deadrac_net_read_i32(&r);

    if (!deadrac_net_read_field(&r, answer.about, sizeof answer.about) || r.n != 10) {
        return 0;
    }

    answer.capacity = deadrac_net_read_i32(&r);
    deadrac_net_read_u8(&r); /* Up Your Arsenal's modes */
    answer.flags = deadrac_net_read_u8(&r);
    answer.admins = deadrac_net_read_i32(&r);

    if (answer.players < 0 || answer.games < 0 || answer.capacity <= 0 || answer.admins < 0) {
        return 0;
    }

    if (answer.name[0] == 0) {
        snprintf(answer.name, sizeof answer.name, "%.*s", (int)sizeof answer.name - 1, s->host);
    }

    answer.ping = job->ping;
    *s = answer;

    return 1;
}

static void ask_next(void) {
    if (servers.job != NULL) {
        if (!mp_status_done(servers.job)) {
            return;
        }

        /* The list may have changed since the question. */
        struct server* s = find(servers.job->host, servers.job->port);

        if (s != NULL) {
            s->live = read_answer(s, servers.job) || s->hub;
            s->asked = 2;
        }

        mp_status_drop(servers.job);
        servers.job = NULL;
    }

    for (int n = 0; n < servers.count && servers.job == NULL; n++) {
        if (servers.row[n].asked == 1) {
            servers.job = mp_status_ask(servers.row[n].host, servers.row[n].port, "", STATUS_BROWSER);
            servers.row[n].asked = servers.job != NULL ? 1 : 2;
        }
    }
}

void rac4_front_ask_servers(void) {
    const int64_t now = deadrac_net_ms();

    if (servers.asked != 0 && now - servers.asked < ASK_MS) {
        return;
    }

    servers.asked = now;
    list();

    for (int n = 0; n < servers.count; n++) {
        servers.row[n].asked = 1;
    }
}

void rac4_front_ask_here(const char* here, int at_once) {
    const int64_t now = deadrac_net_ms();

    if (!at_once && now - servers.asked < HERE_MS) {
        return;
    }

    for (int n = 0; n < servers.count; n++) {
        char address[262];

        write_address(address, &servers.row[n]);

        if (strcmp(address, here) == 0) {
            servers.row[n].asked = 1;
            servers.asked = now;
        }
    }
}

static int is_listed(const char list[][261], int count, const char* address) {
    for (int n = 0; n < count; n++) {
        if (strcmp(list[n], address) == 0) {
            return 1;
        }
    }

    return 0;
}

void rac4_front_fill_servers(deadrac_front_state* state, const char* here) {
    const deadrac_social_profile* profile = deadrac_social_read();

    list();
    ask_next();

    for (int n = 0; n < servers.count; n++) {
        const struct server* s = &servers.row[n];
        deadrac_front_server* out = &servers.shown[n];
        char address[262];

        write_address(address, s);
        *out = (deadrac_front_server){.key = key_of(s),
                                      .players = s->players,
                                      .capacity = s->capacity,
                                      .games = s->games,
                                      .ping = s->live ? s->ping : -1,
                                      .admins = s->admins};
        /* The hub lists community servers too. It gives no proof of who runs one. */
        out->flags |= strcmp(address, here) == 0 ? OPENRAC_FRONT_SERVER_HERE : 0;
        out->flags |= s->own ? OPENRAC_FRONT_SERVER_OWN : 0;
        out->flags |= s->asked == 2 && !s->live ? OPENRAC_FRONT_SERVER_AWAY : 0;
        out->flags |= s->flags & STATUS_VOICE ? OPENRAC_FRONT_SERVER_VOICE : 0;
        out->flags |= s->flags & STATUS_RANKED ? OPENRAC_FRONT_SERVER_RANKED : 0;
        out->flags |= s->flags & STATUS_LOCKED ? OPENRAC_FRONT_SERVER_LOCKED : 0;

        /* A player without an account has the stars of this PC. */
        if (profile == NULL || profile->key[0] == 0) {
            out->flags |= find_star(address) >= 0 ? OPENRAC_FRONT_SERVER_FAVOURITE : 0;
        } else {
            out->flags |= is_listed(profile->favourites, profile->favourite_count, address)
                              ? OPENRAC_FRONT_SERVER_FAVOURITE
                              : 0;
            out->flags |= is_listed(profile->recent, profile->recent_count, address)
                              ? OPENRAC_FRONT_SERVER_RECENT
                              : 0;
        }

        for (int k = 0; profile != NULL && k < profile->friend_count; k++) {
            out->friends +=
                profile->friends[k].online
                && strncmp(profile->friends[k].server, address, strlen(address)) == 0;
        }

        out->flags |= out->friends > 0 ? OPENRAC_FRONT_SERVER_FRIENDS : 0;
        snprintf(out->name, sizeof out->name, "%s", s->name);
        snprintf(out->region, sizeof out->region, "%s", s->region);
        snprintf(out->about, sizeof out->about, "%s", s->about);
    }

    state->servers = servers.shown;
    state->server_count = servers.count;
}

int rac4_front_official(const char* host, int port) {
    const struct server* s = find(host, port);

    return s != NULL && (servers.shown[s - servers.row].flags & OPENRAC_FRONT_SERVER_OFFICIAL);
}

void rac4_front_server_address(uint64_t key, char out[262]) {
    out[0] = 0;

    for (int n = 0; n < servers.count; n++) {
        if (key_of(&servers.row[n]) == key) {
            write_address(out, &servers.row[n]);
        }
    }
}

void rac4_front_first_server(char out[262]) {
    list();
    out[0] = 0;

    if (servers.count > 0) {
        write_address(out, &servers.row[0]);
    }
}

int rac4_front_add_server(const char* text, char out[262]) {
    char host[254];
    const int port = rac4_front_split(text, host);

    if (port == 0 || !mp_known_add(host, port)) {
        return 0;
    }

    list();
    servers.asked = 0;

    const struct server* s = find(host, port);

    if (s != NULL) {
        write_address(out, s);
    }

    return s != NULL;
}

void rac4_front_remove_server(uint64_t key) {
    for (int n = 0; n < servers.count; n++) {
        if (key_of(&servers.row[n]) == key) {
            char address[262];

            write_address(address, &servers.row[n]);

            if (find_star(address) >= 0) {
                rac4_front_star(address, 0);
            }

            mp_known_remove(servers.row[n].host, servers.row[n].port);
            list();
            return;
        }
    }
}
