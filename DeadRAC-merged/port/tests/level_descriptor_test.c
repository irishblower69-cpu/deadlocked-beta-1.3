/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * A synthetic 25-program descriptor exercises host bounds beyond RAC1's retail count.
 * A map changes the displayed name, not the program addresses or the catalog's bounds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "deadrac/game_host.h"

/* Stops the program with the line and the condition when the condition is false. */
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%d: %s\n", __LINE__, #c);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

/* The game's front end and map, set by the test. */
const deadrac_front_end* deadrac_game_front_end;
const struct deadrac_map_config* deadrac_game_map;

/* Checks the level bounds of a 25-level front end and the names shown with and without a map. */
int main(void) {
    const char* names[25] = {0};

    names[0] = "First";
    names[19] = "Twentieth";
    names[24] = "Last";
    const deadrac_front_end front_end = {.levels = 25, .level_names = names};

    CHECK(!deadrac_game_has_level(0));
    deadrac_game_front_end = &front_end;
    CHECK(deadrac_game_has_level(0));
    CHECK(deadrac_game_has_level(19));
    CHECK(deadrac_game_has_level(24));
    CHECK(!deadrac_game_has_level(25));
    CHECK(!deadrac_game_has_level(-1));
    CHECK(!deadrac_game_has_level(-2));
    CHECK(!deadrac_game_has_level(98));
    CHECK(!deadrac_game_has_level(99));
    CHECK(strcmp(deadrac_game_level_name(19), "Twentieth") == 0);
    const struct deadrac_map_config map = {.name = "Test island", .level = 0};
    deadrac_game_map = &map;
    CHECK(strcmp(deadrac_game_level_name(0), "Test island") == 0);
    CHECK(strcmp(deadrac_game_level_name(19), "Twentieth") == 0);
    deadrac_game_map = NULL;
    CHECK(strcmp(deadrac_game_level_name(0), "First") == 0);
    CHECK(strcmp(deadrac_game_level_name(25), "boot") == 0);

    return 0;
}
