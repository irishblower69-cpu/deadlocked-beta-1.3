/* SPDX-License-Identifier: GPL-3.0-or-later
 * The on-screen display in a picture wider than the television's. The game lays its 2D out for 4:3,
 * and the port keeps that in the middle of the picture. In play the pieces at the sides (weapon, bolts,
 * d-pad, map) go out to the window's sides, each whole; menus, messages, the mission banner and the
 * results stay as the game laid them out.
 *
 * A page (func_L00_00697F48) has 35 places for its top elements, and each kind of element has its own
 * place: that says what it is, whatever it shows and wherever it slides. Pages 0 to 3 are the players',
 * 4 is over all of them.
 *
 * These are the levels' copies (func_005002A8, func_0050C2B0 and their data in the boot program, which
 * shows only menus). */
#include <stdint.h>

#include "game_protos.h"
#include "openrac/coop.h"
#include "openrac/guest.h"

#define PAGE_ELEMENTS 0x58u
#define PAGE_NUMBER   0x1C8u
#define PLAYERS       4 /* the pages below this number are the players' */

/* The places of a player's page that lie at a side (the numbers gui_set_page_root is called with). */
#define PLACE_BOLTS   5
#define PLACE_DPAD    6
#define PLACE_MAP     7
#define PLACE_WEAPONS 11 /* and the quick select under it */

#define MAPS           0x0030E980u /* a player's map, 0x170 bytes: left and right edge of its frame */
#define MAP_BYTES      0x170u
#define MAP_LEFT       0x12Cu
#define MAP_RIGHT      0x130u

#define GS_NOP    0x7F
#define HUD_PIECE 0x4850000000000000ull /* GifInterpreter::kHudPieceMarker */
#define HUD_PANEL 0x0000000100000000ull /* GifInterpreter::kHudPanel */

static gaddr s_page;     /* the player's page being drawn, 0 for none */
static float s_left;     /* the player's view in the picture, 0 to 1 */
static float s_right;
static int s_in_middle;  /* inside a layout of the middle: its parts are panels that slide in and out */
static int s_open;       /* a piece is open: what is in it goes with it */

int func_L00_006A47A0__game(int element, int parent, float alpha);
int func_L00_00697F48__game(int handle);

/* What a call hands over beside its named arguments: whole 128-bit registers and the third one, the
 * axes the element is drawn along. A call in between clears it. */
typedef struct {
    uint64_t low[4];
    uint64_t high[4];
    int low_set;
    int high_set;
} Registers;

static Registers registers_now(void) {
    Registers r;

    for (int i = 0; i < 4; ++i) {
        r.low[i] = openrac_guest_quad_args[i];
        r.high[i] = openrac_guest_hi_args[i];
    }
    r.low_set = openrac_guest_quad_pending;
    r.high_set = openrac_guest_hi_pending;
    return r;
}

static void registers_again(const Registers* r) {
    for (int i = 0; i < 4; ++i) {
        openrac_guest_quad_args[i] = r->low[i];
        openrac_guest_hi_args[i] = r->high[i];
    }
    openrac_guest_quad_pending = r->low_set;
    openrac_guest_hi_pending = r->high_set;
}

/* Draws `element` `side` of the way out in its view (-1 left, 1 right). */
static int draw_piece(int element, int parent, float alpha, float side, const Registers* r) {
    const float width = s_right - s_left;
    /* A view beside another has one side at the window's and one in its middle. */
    const float part = openrac_coop_on() ? side * width : s_left + s_right - 1.0f + side * width;

    s_open = 1;
    func_L00_00679210(GS_NOP, HUD_PIECE | (uint32_t)(int32_t)(part * 256.0f), 0);
    registers_again(r);
    const int result = func_L00_006A47A0__game(element, parent, alpha);
    func_L00_00679210(GS_NOP, HUD_PIECE, 0);
    s_open = 0;
    return result;
}

/* Draws a part of a layout in the middle; one that waits outside the picture waits outside a wider one. */
static int draw_panel(int element, int parent, float alpha, const Registers* r) {
    s_open = 1;
    func_L00_00679210(GS_NOP, HUD_PIECE | HUD_PANEL, 0);
    registers_again(r);
    const int result = func_L00_006A47A0__game(element, parent, alpha);
    func_L00_00679210(GS_NOP, HUD_PIECE | HUD_PANEL, 0);
    s_open = 0;
    return result;
}

/* The map's middle across the picture: in the corner in play, and where it opens. */
#define MAP_CORNER 0.89f
#define MAP_OPENED 0.62f

static float map_side(void) {
    const gaddr map = OPENRAC_LDATA(0, MAPS) + GREF(uint32_t, s_page + PAGE_NUMBER) * MAP_BYTES;
    const float middle = 0.5f * (GREF(float, map + MAP_LEFT) + GREF(float, map + MAP_RIGHT));
    const float side = (middle - MAP_OPENED) / (MAP_CORNER - MAP_OPENED);

    return side < 0.0f ? 0.0f : side > 1.0f ? 1.0f : side;
}

int func_L00_006A47A0(int element, int parent, float alpha) {
    if (s_page == 0 || s_open) {
        return func_L00_006A47A0__game(element, parent, alpha);
    }

    const Registers r = registers_now();

    if (s_in_middle) {
        return draw_panel(element, parent, alpha, &r);
    }

    int place = -1;
    for (int i = 0; i < 35 && (gaddr)parent == s_page && GREF(uint32_t, s_page + PAGE_NUMBER) < PLAYERS; ++i) {
        if (GREF(gaddr, s_page + PAGE_ELEMENTS + 4u * (gaddr)i) == (gaddr)element) {
            place = i;
            break;
        }
    }
    if (place == PLACE_BOLTS || place == PLACE_MAP) {
        return draw_piece(element, parent, alpha, place == PLACE_MAP ? map_side() : 1.0f, &r);
    }
    if (place == PLACE_DPAD || place == PLACE_WEAPONS) {
        return draw_piece(element, parent, alpha, -1.0f, &r);
    }
    s_in_middle = 1;
    func_L00_00679210(GS_NOP, HUD_PIECE | HUD_PANEL, 0);
    registers_again(&r);
    const int result = func_L00_006A47A0__game(element, parent, alpha);
    func_L00_00679210(GS_NOP, HUD_PIECE, 0);
    s_in_middle = 0;
    return result;
}

int func_L00_00697F48(int handle) {
    const Registers r = registers_now();
    const gaddr page = handle != 0 ? GREF(gaddr, (gaddr)handle) : 0;

    if (page != 0) {
        const int number = GREF(int32_t, page + PAGE_NUMBER);

        s_left = 0.0f;
        s_right = 1.0f;
        if (number >= 0 && number < PLAYERS) {
            const gaddr view = (gaddr)func_L00_005AE810(func_L00_005AE858(number));

            if (GREF(float, view + 4u) > GREF(float, view)) {
                s_left = GREF(float, view);
                s_right = GREF(float, view + 4u);
            }
        }
        s_page = page;
    }
    registers_again(&r);
    const int result = func_L00_00697F48__game(handle);
    s_page = 0;
    return result;
}
