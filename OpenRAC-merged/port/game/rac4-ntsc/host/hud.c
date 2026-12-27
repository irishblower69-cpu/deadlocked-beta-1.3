/* SPDX-License-Identifier: GPL-3.0-or-later
 * "HUD: Edges": in play the on-screen display (health, weapon, bolts, map) goes out to the sides of a
 * picture wider than the television's. The game draws every element of a page in one function; the
 * window parts them at the middle and moves each side (GifInterpreter::hud_side). Menus are pages too:
 * they are drawn outside play and stay in the middle. */
#include <stdint.h>

#include "game_protos.h"
#include "openrac/frame.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"

#define LIST_POINTER OPENRAC_LDATA(0, (gaddr)0x00222EE0u) /* as host/render.c */
#define GAME_STATE   0x0021DDB4u /* 0 in play */
#define HERO_COUNT   0x0021DDA4u /* the address of the number of players */

static void side_here(int side) {
    openrac_frame_anchor_at(LIST_POINTER);
    openrac_frame_hud_side(side, 0);
}

/* Draws the screens and elements of a page. */
int func_L00_00697F48__game(int page);
int func_L00_00697F48(int page) {
    const gaddr heroes = GREF(gaddr, HERO_COUNT);
    const int alone = heroes != 0 && heroes < 0x02000000u && GREF(int32_t, heroes) <= 1;
    const int side = GREF(int32_t, GAME_STATE) == 0 && alone ? openrac_game_hud_side() : 0;

    if (side == 0) {
        return func_L00_00697F48__game(page);
    }
    side_here(side);
    const int result = func_L00_00697F48__game(page);
    side_here(0);
    return result;
}
