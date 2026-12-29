/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the lobby's screens ask of parts this port does otherwise or does not have: the picture behind
 * the menus is the disc's own, the campaign together has its own menu. */
#include <stdio.h>
#include <stddef.h>

#include "menu_backdrop.h"
#include "mp_front_live.h"
#include "deadrac/frame.h"
#include "deadrac/game_host.h"
#include "rac4_game.h"
#include "textures.h"

void rac4_menu_backdrop_next(int score) {
    (void)score;
}

void rac4_menu_backdrop_draw(void) {
}

void rac4_keep_loading_page(void) {
}

void rac4_show_loading_page(void) {
}

/* The HUD bank's tables: number -> (palette, picture), pictures, palettes (0x0045EC28). */
#define HUD_PAIRS 0x0023F444u
#define HUD_IMAGES 0x0023F448u
#define HUD_PALETTES 0x0023F44Cu

unsigned long long func_L00_005CAB40(int number);

int rac4_icon_image(int number, deadrac_game_ui_image* out) {
    const uint64_t texture = func_L00_005CAB40(number);
    const gaddr pair = RAC4_HERE(gaddr, HUD_PAIRS) + 4u * (gaddr)number;
    const gaddr palette = RAC4_HERE(gaddr, HUD_PALETTES) + 8u * (gaddr)GREF(int16_t, pair);
    const gaddr image = RAC4_HERE(gaddr, HUD_IMAGES) + 8u * (gaddr)GREF(int16_t, pair + 2u);
    const unsigned kind = (unsigned)(texture >> 20) & 0x3Fu;

    if (kind != 0x13 && kind != 0x14 && kind != 0x1B) {
        return 0;
    }

    out->pixels = GREF(gaddr, image);
    out->palette = GREF(gaddr, palette);
    out->width = (uint16_t)(1u << ((texture >> 26) & 0xFu));
    out->height = (uint16_t)(1u << ((texture >> 30) & 0xFu));
    out->bits = kind == 0x14 ? 4 : 8;
    out->swizzled = out->bits != 8 ? 0 : OPENRAC_UI_SWIZZLED_PALETTE;
    out->reserved[0] = out->reserved[1] = 0;

    return out->pixels != 0 && out->palette != 0;
}

int rac4_front_coop_command(const deadrac_front_command* command) {
    (void)command;

    return 0;
}

int rac4_front_coop_enter(const char* code, int route) {
    (void)code, (void)route;

    return 0;
}

void deadrac_frame_unclipped(int on) {
    (void)on;
}

/* The second player's controller is checked where they join (deadrac_game_two_players). */
int deadrac_game_player_input(int port, char* name, int size) {
    (void)port;

    if (name != NULL && size > 0) {
        name[0] = 0;
    }

    return 1;
}

const char* deadrac_game_quick_phrase(int id, const char* text) {
    static const char* const EMPTY = "";

    if (id < 0 || id >= 8) {
        return EMPTY;
    }
    if (text != NULL) {
        snprintf(deadrac_online.hud.phrases[id], sizeof deadrac_online.hud.phrases[id], "%s", text);
    }

    return deadrac_online.hud.phrases[id];
}

/* The rooms and the state of a campaign: none come from this lobby. */
void rac4_front_fill_coop(deadrac_front_state* state) {
    (void)state;
}

void rac4_front_say_coop(char* out, size_t size, const uint8_t* advert, size_t bytes) {
    (void)advert, (void)bytes;

    if (size > 0) {
        out[0] = 0;
    }
}
