/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The guest's own name (deadrac/player_name.h), the first line of its file. */
#include "deadrac/player_name.h"

#include <string.h>

#include "deadrac/data_file.h"
#include "deadrac/game_host.h"

#define NAME_FILE "rac4-name.txt"

static struct {
    char text[OPENRAC_PLAYER_NAME_MOST + 1];
    int loaded;
} name;

/* Copies `text` without the spaces around it. Returns 0 when a server would refuse it. */
static int take(char out[OPENRAC_PLAYER_NAME_MOST + 1], const char* text) {
    text += strspn(text, " ");

    size_t n = strlen(text);

    while (n > 0 && text[n - 1] == ' ') {
        n--;
    }

    if (n > OPENRAC_PLAYER_NAME_MOST) {
        return 0;
    }

    for (size_t i = 0; i < n; i++) {
        if (text[i] < ' ' || text[i] > '~') {
            return 0;
        }
    }

    memcpy(out, text, n);
    out[n] = 0;

    return 1;
}

const char* deadrac_player_name(void) {
    if (!name.loaded) {
        char text[256];

        name.loaded = 1;

        if (deadrac_data_file_read(NAME_FILE, text, sizeof text) > 0) {
            text[strcspn(text, "\r\n")] = 0;
            take(name.text, text);
        }
    }

    return name.text;
}

int deadrac_player_name_set(const char* text) {
    char next[OPENRAC_PLAYER_NAME_MOST + 1];

    deadrac_player_name();

    if (!take(next, text)) {
        return 0;
    }

    if (strcmp(next, name.text) != 0) {
        memcpy(name.text, next, sizeof next);

        if (!deadrac_data_file_write(NAME_FILE, next)) {
            deadrac_game_warn("the player's name cannot be saved");
        }
    }

    return 1;
}
