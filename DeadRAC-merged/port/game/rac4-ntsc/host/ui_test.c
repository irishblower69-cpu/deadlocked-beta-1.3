/* SPDX-License-Identifier: GPL-3.0-or-later
 * OPENRAC_RAC4_UI_TEST=FILE: opens the game's own screens for a test that looks at their layout. When
 * FILE exists at a frame's start its lines are done and it is deleted (read again next frame):
 *   mode N      the first player's screen mode (0 play, 1 pause, 2 menu, 3 mission banner, 4 results)
 *   page N      the menu's page N, in mode 2
 *   poke A V    the word at level 0's address A (hex), in the loaded level's data
 *   word A V    the word at A as it is
 * Without the variable nothing here runs. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "game_protos.h"
#include "deadrac/game_host.h"
#include "deadrac/guest.h"

void rac4_ui_test_frame(void) {
    static const char* path;
    static int looked;
    if (!looked) {
        looked = 1;
        path = getenv("OPENRAC_RAC4_UI_TEST");
    }
    FILE* f = path != NULL ? fopen(path, "r") : NULL;
    if (f == NULL) {
        return;
    }
    char line[128];
    while (fgets(line, sizeof line, f) != NULL) {
        unsigned at;
        unsigned value;
        int n;
        if (sscanf(line, "mode %d", &n) == 1) {
            func_L00_0061F8C8(0, n);
        } else if (sscanf(line, "page %d", &n) == 1) {
            func_L00_00622AA8(0, n);
            func_L00_0061F8C8(0, 2);
        } else if (sscanf(line, "poke %x %x", &at, &value) == 2) {
            GREF(uint32_t, OPENRAC_LDATA(0, at)) = value;
        } else if (sscanf(line, "word %x %x", &at, &value) == 2) {
            GREF(uint32_t, at) = value;
        }
    }
    fclose(f);
    remove(path);
}
