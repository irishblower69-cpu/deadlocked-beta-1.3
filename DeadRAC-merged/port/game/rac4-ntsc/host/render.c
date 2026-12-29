/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Ratchet: Deadlocked (NTSC-U): native level renderers (modeled on rac3-pal/host/render.c),
 * plus tail-jump thunk wrappers whose 8-byte MIPS `j <target>; nop` bodies do not expose
 * their target's argument registers to hostgen's signature pass.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_protos.h"
#include "deadrac/coop.h"
#include "deadrac/frame.h"
#include "deadrac/game_host.h"
#include "deadrac/guest.h"
#include "deadrac/picture.h"

/* Level 0's globals, relocated to whichever level is currently loaded. */
#define L00(a) OPENRAC_LDATA(0, (gaddr)(a))

/* Level 0's addresses (verified from 00_multiplayer_menu.elf):
 * - list_pointer: DrawTfrag (0x0066E638 + 0x88) reads 0x00222EE0
 * - camera_rows: BuildViewMatrices (0x005ABAA8 + 0x14/0x30) uses 0x0022C9E0 (eye -0x20, view -0x160)
 * - view_context: BuildViewMatrices/UpdateFog uses 0x0023C640 (+0xB0/+0xB4 tan half-FOV)
 * - moby_max_distance: MobyProc (0x005E4618 + 0x170) lw $s7, -13543($gp) = 0x00222498
 * - moby_groups: MobyProc (0x005E4618 + 0xBC) copies 0x0023FC80 to SPR+0x3800
 * - sky_matrix: 0x0066A378 writes 4x4 matrix to 0x0032ACE0 before calling SkyDrawShell 0x00669BC8
 */
#define LIST_POINTER      0x00222EE0u
#define CAMERA_ROWS       0x0022C9E0u
#define VIEW_CONTEXT      0x0023C640u
#define MOBY_MAX_DISTANCE 0x00222498u
#define MOBY_GROUPS       0x0023FC80u
#define SKY_MATRIX        0x0032ACE0u

static void anchor_levels(void) {
    const gaddr ptr = L00(LIST_POINTER);
    if (ptr == 0 || ptr >= 0x02000000u) {
        deadrac_frame_anchor(0);
        return;
    }
    const gaddr at = GREF(gaddr, ptr);
    deadrac_frame_anchor(at < 0x02000000u ? at : 0);
}

/* ---- Split screen ----
 * With two players or more the level draws one view after the other (func_L00_00595F48), each with its
 * camera and scissor, D_0021E6A8 views less one and D_0021DD9C the one it draws. */
#define SPLIT_VIEWS  0x0021E6A8u /* the views less one */
#define DRAWN_VIEW   0x0021DD9Cu
#define VIEW_SCISSOR 0x240u /* left, right, top, bottom, the last pixels */

#define SCREEN_W 512.0f
#define SCREEN_H 416.0f

static unsigned s_tick;

/* Online each PC shows its own player's view on the whole screen; OPENRAC_COOP_SPLIT=1 keeps it where
 * the split screen has it. */
static int own_view_full(void) {
    static int split = -1;
    if (split < 0) {
        const char* v = getenv("OPENRAC_COOP_SPLIT");
        split = v != NULL && v[0] == '1';
    }
    return deadrac_coop_on() && !split && (int)GREF(int32_t, L00(SPLIT_VIEWS)) == 1;
}

/* The world's layers go to the frame with the camera of the view. A view on the whole screen is as
 * wide as the game has it and as high as the whole screen is for that width; the game's own number is
 * put back, as both copies online must hold the same. */
static void record_world(unsigned layers) {
    const gaddr context = L00(VIEW_CONTEXT);
    const float high = GREF(float, context + 0xB4u);
    const float w = (float)(GREF(int32_t, context + VIEW_SCISSOR + 4u) + 1 - GREF(int32_t, context + VIEW_SCISSOR));
    const float h = (float)(GREF(int32_t, context + VIEW_SCISSOR + 12u) + 1
                            - GREF(int32_t, context + VIEW_SCISSOR + 8u));

    if (own_view_full() && w > 0.0f && h > 0.0f) {
        GREF(float, context + 0xB4u) = high * (SCREEN_H / h) / (SCREEN_W / w);
    }
    deadrac_frame_world(layers);
    GREF(float, context + 0xB4u) = high;
}

/* Before anything of a view is recorded: starts the view when it is another than the last. Returns 0
 * for one this PC does not show (online co-op: the other player's). */
static int view_shown(void) {
    static unsigned at_tick = ~0u;
    static int open = -1;
    const int more = (int)GREF(int32_t, L00(SPLIT_VIEWS));
    const int view = GREF(int32_t, DRAWN_VIEW);

    if (deadrac_guest_overlay() <= 0 || more < 1 || more > 3 || view < 0 || view > more) {
        open = -1;
        return 1;
    }
    /* Said for every view, shown here or not: it decides where the game's tick ends, which has to be
     * the same in both copies online. */
    deadrac_game_picture_spans_sends();
    if (deadrac_coop_on() && view != deadrac_coop_local_port()) {
        return 0;
    }
    if (open != view || at_tick != s_tick) {
        const gaddr s = L00(VIEW_CONTEXT) + VIEW_SCISSOR;
        deadrac_frame_viewport rect = {
            (float)GREF(int32_t, s), (float)GREF(int32_t, s + 8u),
            (float)(GREF(int32_t, s + 4u) + 1), (float)(GREF(int32_t, s + 12u) + 1),
        };
        static int said;
        if (said < 8) {
            ++said;
            fprintf(stderr, "[info] rac4: view %d of %d at %g %g to %g %g, tangents %g %g\n", view, more + 1,
                    rect.x0, rect.y0, rect.x1, rect.y1, GREF(float, L00(VIEW_CONTEXT) + 0xB0u),
                    GREF(float, L00(VIEW_CONTEXT) + 0xB4u));
        }
        open = view;
        at_tick = s_tick;
        if (own_view_full()) {
            rect.x0 = rect.y0 = 0.0f;
            rect.x1 = SCREEN_W;
            rect.y1 = SCREEN_H;
        }
        deadrac_frame_screen(SCREEN_W, SCREEN_H);
        deadrac_frame_view_begin(view, &rect);
    }
    return 1;
}

/* Online each PC shows its own player's part of the split screen, over the whole window: what the game
 * draws in the other's part is left out, and so are the panels and the line between the two. Only the
 * picture: the game runs the same code on both PCs. */
static int s_own_area;

static void own_area(int how) {
    const gaddr s = L00(VIEW_CONTEXT) + VIEW_SCISSOR;
    const float rect[4] = {(float)GREF(int32_t, s), (float)GREF(int32_t, s + 8u),
                           (float)(GREF(int32_t, s + 4u) + 1), (float)(GREF(int32_t, s + 12u) + 1)};
    anchor_levels();
    deadrac_frame_screen(SCREEN_W, SCREEN_H);
    deadrac_frame_area(how, rect);
}

/* A view of the split screen was drawn and the panels after the last were not: the list sent now is
 * not the picture's last. */
static int s_more_views;

int rac4_more_views(void) {
    return s_more_views;
}

/* On a wide screen the game draws two players' views 11/16 of the screen wide, with a picture in the
 * place left beside each. On one PC both are as wide as the screen instead, as the game itself has them
 * on a 4:3 screen: the pictures' places are then 0 wide. The wide screen's own layouts (func_00448A20's
 * second table, one pointer for each layout) are changed, which the views, the pictures and each
 * player's 2D are placed by. The horizontal field opens with the width, so nothing is stretched and the
 * game's own tests of what a view sees fit it. Not online, where each PC shows one view. */
#define WIDE_LAYOUTS 0x004C4B50u
#define LAYOUT_BYTES 0x28u /* left, right, top, bottom, width, height, centre x and y, mode, zoom */

static void widen_two_views(void) {
    if (deadrac_coop_on() || deadrac_guest_overlay() <= 0) {
        return;
    }
    for (unsigned layout = 1; layout <= 2; ++layout) {
        const gaddr at = GREF(gaddr, L00(WIDE_LAYOUTS) + 4u * layout);

        if (at < 0x00100000u || at + LAYOUT_BYTES > 0x02000000u) {
            continue;
        }
        const float width = GREF(float, at + 0x10u);

        if (!(width > 0.5f && width < 1.0f)) {
            continue; /* widened already */
        }
        GREF(float, at) = 0.0f;
        GREF(float, at + 4u) = 1.0f;
        GREF(float, at + 0x10u) = 1.0f;
        GREF(float, at + 0x18u) = 0.0f;
        GREF(float, at + 0x24u) = GREF(float, at + 0x24u) / width;
    }
}

/* Draws one view (its scissor is set). */
void func_L00_005AECE8__game(int view);
void func_L00_005AECE8(int view) {
    widen_two_views();
    s_more_views = (int)GREF(int32_t, L00(SPLIT_VIEWS)) >= 1;
    if (!own_view_full()) {
        func_L00_005AECE8__game(view);
        return;
    }
    s_own_area = view == deadrac_coop_local_port() ? OPENRAC_AREA_STRETCHED : OPENRAC_AREA_HIDDEN;
    own_area(s_own_area);
    func_L00_005AECE8__game(view);
    own_area(OPENRAC_AREA_SHOWN);
    s_own_area = 0;
}

/* The glow and the other passes over a view's finished picture, from 00692B60 to 00692C40 (the boot
 * program's func_004FB860 and func_004FB940): they read the split screen's buffers, which the port does
 * not have, and came out as blocks of noise: online from the start, on one PC once the pause menu had
 * put its pictures there. Left out with more than one view. */
static int split_views(void) {
    return (int)GREF(int32_t, L00(SPLIT_VIEWS)) >= 1;
}

int func_L00_00692B60__game(void);
int func_L00_00692B60(void) {
    if (s_own_area != 0 || split_views()) {
        own_area(OPENRAC_AREA_HIDDEN);
    }
    return func_L00_00692B60__game();
}

int func_L00_00692C40__game(void);
int func_L00_00692C40(void) {
    const int result = func_L00_00692C40__game();
    if (s_own_area != 0 || split_views()) {
        own_area(s_own_area);
    }
    return result;
}

/* The panels beside the two views on one PC: the views fill a wide window, and so do the panels. */
static int s_panels_wide;

static void panels_wide(int on) {
    static const float screen[4] = {0.0f, 0.0f, SCREEN_W, SCREEN_H};
    if (on == s_panels_wide) {
        return;
    }
    s_panels_wide = on;
    anchor_levels();
    deadrac_frame_screen(SCREEN_W, SCREEN_H);
    deadrac_frame_area(on ? OPENRAC_AREA_STRETCHED : OPENRAC_AREA_SHOWN, screen);
}

/* The number of views less one, kept back while the panels beside them are left out. */
static int s_views_kept;

static void give_views_back(void) {
    if (s_views_kept != 0) {
        GREF(int32_t, L00(SPLIT_VIEWS)) = s_views_kept;
        s_views_kept = 0;
    }
}

/* The menus and messages of one player's view, or the ones over both (4), which the game draws right
 * after the panels: they see the real number of views. */
void func_00496A78__game(int player);
void func_00496A78(int player) {
    give_views_back();
    panels_wide(0);
    func_00496A78__game(player);
}

/* The two panels beside the views and the line between them, then the messages over both. An own view
 * on the whole screen has no panels: the game's code is told of one view until it gets to the messages.
 * Not by an area: all of it is one block of the display list, which has no place inside for a mark.
 * Both PCs do the same, so their memory stays the same. */
int func_L00_005940A0__game(void);
int func_L00_005940A0(void) {
    s_more_views = 0;
    if (own_view_full()) {
        s_views_kept = (int)GREF(int32_t, L00(SPLIT_VIEWS));
        GREF(int32_t, L00(SPLIT_VIEWS)) = 0;
    } else if (split_views()) {
        panels_wide(1);
    }
    const int result = func_L00_005940A0__game();
    give_views_back();
    panels_wide(0);
    return result;
}

/* DrawTfrag (L00:0x0066E638): terrain pass and world anchor in the display list. */
int func_L00_0066E638(void) {
    if (!view_shown()) {
        return 0;
    }
    deadrac_game_draw(OPENRAC_DRAW_TERRAIN);
    anchor_levels();
    record_world(OPENRAC_DRAW_TERRAIN);
    return 0;
}

/* DrawTies (L00:0x006703A0). */
void func_L00_006703A0(void) {
    if (!view_shown()) {
        return;
    }
    deadrac_game_draw(OPENRAC_DRAW_TIES);
}

/* DrawShrubs (L00:0x00666EF8). */
void func_L00_00666EF8(void) {
    if (!view_shown()) {
        return;
    }
    deadrac_game_draw(OPENRAC_DRAW_SHRUBS);
}

/* SkyDrawShell (L00:0x00669BC8). */
int func_L00_00669BC8(int shell) {
    if (!view_shown()) {
        return 0;
    }
    deadrac_game_world_view();
    const gaddr mat = L00(SKY_MATRIX);
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };
    if (mat != 0 && mat + sizeof(m) <= 0x02000000u) {
        memcpy(m, G(mat), sizeof(m));
    }
    deadrac_game_sky_shell(shell, m);
    deadrac_game_draw(OPENRAC_DRAW_SKY);
    return 0;
}

/* MobyProc's drawn flag (+0x31), matching Deadlocked's MobyProc (0x005E4618):
 * occlusion bytes are at +0x2E (mask) and +0x2F (group index), modeBits at +0x34,
 * alpha at +0x23, drawDist at +0x32, state at +0x20. */
static void mark_drawn_mobys_at(gaddr first, int count, gaddr cam_rows, gaddr view_ctx,
                                gaddr max_dist_addr, gaddr groups_addr) {
    if (first == 0 || first >= 0x02000000u) {
        return;
    }
    if (cam_rows < 0x160u || cam_rows >= 0x02000000u || view_ctx == 0 || view_ctx >= 0x02000000u
        || max_dist_addr == 0 || max_dist_addr >= 0x02000000u
        || groups_addr == 0 || groups_addr + 0x80u > 0x02000000u) {
        return;
    }

    float eye[3], block[12], rows[12], tx, ty;
    memcpy(eye, G(cam_rows - 0x20u), sizeof(eye));
    memcpy(block, G(cam_rows - 0x160u), sizeof(block));
    for (int c = 0; c < 3; ++c) {
        rows[c] = block[c * 4 + 2];
        rows[4 + c] = -block[c * 4 + 0];
        rows[8 + c] = -block[c * 4 + 1];
    }
    memcpy(&tx, G(view_ctx + 0xB0u), 4);
    memcpy(&ty, G(view_ctx + 0xB4u), 4);
    if (!(tx > 0.05f && tx < 10.0f)) {
        tx = 0.63f;
    }
    if (!(ty > 0.05f && ty < 10.0f)) {
        ty = tx * 0.756f;
    }
    const float kx = sqrtf(1.0f + tx * tx);
    const float ky = sqrtf(1.0f + ty * ty);
    const gaddr end = first + (gaddr)count * 0x100u;
    const int max_distance = GREF(int, max_dist_addr);
    const uint8_t* groups = G(groups_addr);

    for (gaddr m = first; (count < 0 || m != end) && m - first < 0x100u * 4096u; m += 0x100u) {
        if (m + 0x100u > 0x02000000u) {
            break;
        }
        uint8_t* b = G(m);
        const int8_t state = (int8_t)b[0x20];
        if (state == -1) {
            break;
        }
        if (state < 0) {
            continue;
        }
        const uint8_t grp = b[0x2F];
        int drawn = (grp < 0x80u && (b[0x2E] & groups[grp]) != 0)
                    && (*(uint16_t*)(b + 0x34) & 0x81) == 0 && b[0x23] >= 8;
        if (drawn) {
            float sphere[4];
            memcpy(sphere, b, sizeof(sphere));
            const float r = sphere[3] / 1024.0f;
            const float d[3] = {
                sphere[0] / 1024.0f - eye[0],
                sphere[1] / 1024.0f - eye[1],
                sphere[2] / 1024.0f - eye[2],
            };
            int distance = *(int16_t*)(b + 0x32);
            if (max_distance > 0 && distance > max_distance) {
                distance = max_distance;
            }
            const float z = d[0] * rows[0] + d[1] * rows[1] + d[2] * rows[2];
            const float x = d[0] * rows[4] + d[1] * rows[5] + d[2] * rows[6];
            const float y = d[0] * rows[8] + d[1] * rows[9] + d[2] * rows[10];
            drawn = z <= (float)distance && z + r > 32.0f / 1024.0f
                    && fabsf(x) - r * kx <= tx * z && fabsf(y) - r * ky <= ty * z;
        }
        b[0x31] = (uint8_t)(drawn ? 1 : 0);
    }
}

static void mark_drawn_mobys(gaddr first, int count) {
    mark_drawn_mobys_at(first, count, L00(CAMERA_ROWS), L00(VIEW_CONTEXT), L00(MOBY_MAX_DISTANCE),
                        L00(MOBY_GROUPS));
}

/* MobyProc (L00:0x005E4618): returns unchanged job list end `a1` (stored by func_L00_005DEB48). */
int func_L00_005E4618(int a0, int a1, int a2, int a3) {
    (void)a3;
    mark_drawn_mobys((gaddr)a0, a2);
    if (!view_shown()) {
        return a1;
    }
    anchor_levels();
    if (a2 < 0) {
        deadrac_frame_world_mobys();
    }
    deadrac_game_draw(OPENRAC_DRAW_MOBYS);
    deadrac_frame_mobys((gaddr)a0, a2);
    return a1;
}

/* 8-byte MIPS tail-jump thunks (`j <target>; nop`) whose 1-argument signature is hidden from
 * hostgen's instruction scan because the thunk never touches $a0 itself. */
int func_L00_00520F68(unsigned int a0) {
    return func_L00_004FAD28((gaddr)a0);
}

int func_L00_005E4298(int a0) {
    return func_L00_005E1090(a0);
}

int func_L01_0058E0D8(int a0) {
    return func_L00_005E1090(a0);
}

/* DrawFrame's per-frame scratchpad vertex lighting and GIF texture-packet patching passes
 * (1:1 equivalents of rac3-pal/host/render.c's TfragLighting/TfragGifs/TieColours/TieGifs/
 * ShrubLighting/ShrubGifs/MobyGifs): the extracted level carries its own vertex lighting
 * and textures, and the native renderers do not build console GIF/VU1 packets. */
int func_L00_0066F768(int a0) {
    (void)a0;
    return 0;
}

int func_L00_0066E598(void) {
    return 0;
}

int func_L00_00674160(void) {
    return 0;
}

void func_L00_006702E0(void) {}

int func_L00_00668B80(int a0) {
    (void)a0;
    return 0;
}

void func_L00_00666DF0(void) {}

int func_L00_005DE2A8(void) {
    return 0;
}

/* PartProc (L00:0x00607BF0, hand-written; the boot program's copy is 0x00490C50), rac3's
 * func_L01_00461CB8 with Deadlocked's addresses: it streams the pool ($gp-relative word 0x00222558,
 * 0x40-byte records, byte 1 bit 7 a free one) to the scratchpad 32 records at a time up to the
 * highest slot in use (0x00222560), and builds VU1 particle packets, which the port does not run:
 * every sprite, spark, smoke puff and explosion fireball went nowhere. Each live record goes to the
 * window instead, as rac3's. Its texture is the 8-byte entry at record byte 2 of the table PartProc
 * sends to scratchpad 0x3000 (0x002760C0, `ld $t0, 0x3000($t1)`), as rac3's: the high half the
 * pixels' address << 4 with the log2 of the side, the low half the palette's address << 4 with,
 * unlike rac3's, the palette's CPSM in the low nibble (its uploader 0x00608818 puts it in TEX0 bit
 * 51 and sends 0x400 - CPSM * 0x100 bytes). Unlike rac3's, the pixels are kept as the PSMCT32
 * rectangle the uploader sends (half the side each way), so read linearly they came out as stripes. */
#define PARTICLE_POOL     0x00222558u
#define PARTICLE_HIGHEST  0x00222560u
#define PARTICLE_TEXTURES 0x002760C0u

/* The live particles of `pool`, up to slot `highest`, to the window. */
static void particles_to_window(gaddr pool, int highest, gaddr table) {
    if (pool == 0 || pool >= 0x01FE0000u) {
        return;
    }
    for (int i = 0; i <= highest && i < 2048; ++i) {
        const gaddr at = pool + (gaddr)i * 0x40;
        const uint8_t* r = G(at);
        if ((r[1] & 0x80) != 0) {
            continue;
        }
        uint64_t entry;
        memcpy(&entry, G(table + (gaddr)r[2] * 8), 8);
        deadrac_game_particle_psm(
            r,
            (uint32_t)(entry >> 32) >> 4,
            (uint32_t)entry >> 4,
            (int)(entry & 0xF) | OPENRAC_PARTICLE_CT32_PIXELS,
            (int)((entry >> 32) & 0xF),
            0x80000000u | ((at >> 6) & 0x7FFFFu) << 8 | r[0]
        );
    }
}

int func_L00_00607BF0(void) {
    particles_to_window(
        GREF(gaddr, L00(PARTICLE_POOL)), GREF(int, L00(PARTICLE_HIGHEST)), L00(PARTICLE_TEXTURES)
    );
    return 0;
}

/* The sky header's twinkling stars to the window, each a 0x20-byte record laid out as the first
 * game's sky sprites (rac1/host/render_native.c): +0x02 the sky texture (negative: not drawn),
 * +0x03 the blend, +0x04 RGBA, +0x08 the turn, +0x10 the position round the eye, +0x1C the size.
 * The header has their count at +0x08, the texture table at +0x10 and the records at +0x1C. */
static void sky_stars_to_window(gaddr sky) {
    if (sky == 0 || sky + 0x20u > 0x02000000u) {
        return;
    }
    const unsigned count = GREF(uint16_t, sky + 0x08u);
    const gaddr textures = GREF(gaddr, sky + 0x10u);
    const gaddr records = GREF(gaddr, sky + 0x1Cu);
    if (records == 0 || records >= 0x02000000u || count * 0x20u > 0x02000000u - records
        || textures == 0 || textures >= 0x01FFF000u) {
        return;
    }
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t* r = G(records + (gaddr)i * 0x20u);
        if ((int8_t)r[2] < 0) {
            continue;
        }
        uint64_t tex0;
        memcpy(&tex0, G(textures + (gaddr)r[2] * 16u), 8);
        deadrac_game_sky_sprite(r, tex0);
    }
}

/* SkySpriteProc (L00:0x00669F98, hand-written; the boot program's copy is 0x004DF468): the stars
 * the game scatters over a night or space sky (func_004DE880) and makes twinkle (func_004DEAE0).
 * They went out as VU1 particle packets, which the port does not run. */
#define SKY_HEADER 0x00222D80u

int func_L00_00669F98(void) {
    if (view_shown()) {
        sky_stars_to_window(GREF(gaddr, L00(SKY_HEADER)));
    }
    return 0;
}

/* The levels' world quad (func_L00_005B59E0, the boot program's func_0044DB58: a0 the list, a1 a quad
 * record as rac3's DrawWorldQuad takes: four corners (+0x00), four RGBA words (+0x40), four ST pairs
 * (+0x50), then CLAMP_1, TEX0_1, TEX1_1 and ALPHA_1 (+0x70..+0x88); a2, when set, a matrix the
 * corners go through first) appends its corners for a VU1 program, which the port does not run.
 * The flight between planets draws the destination this way: the planet's update (the levels' copy
 * of func_004F5E48, level 0's 0x00688010) faces a quad to the camera, textured with the picture the
 * flight's state holds (level 0's 0x00335FF8: +0 the picture, +8 the TEX0 func_004F3440 took for it;
 * a picture starts with the word 0x50494632, its CLUT at +0x20 and its 8-bit pixels at +0x420).
 * That quad is drawn natively from the picture, as rac3-pal's flight planet; any other goes the
 * game's way. */
int rac4_loading_active(void);

#define FLIGHT_STATE 0x00335FF8u
#define PICTURE_MAGIC 0x50494632u /* a picture's first word, as the game checks it */

void func_L00_005B59E0__game(int a0, int a1, int a2, int a3);

static int flight_planet_quad(gaddr record, gaddr matrix, gaddr state) {
    if (record == 0 || state == 0 || state + 0x10u > 0x02000000u) {
        return 0;
    }
    deadrac_game_quad q;
    memset(&q, 0, sizeof(q));
    memcpy(&q.tex0, G(record + 0x78u), 8);
    const gaddr picture = GREF(gaddr, state);
    if (q.tex0 == 0 || GREF(uint64_t, state + 8u) != q.tex0 || picture < 0x00100000u
        || picture + 0x420u > 0x02000000u || GREF(uint32_t, picture) != PICTURE_MAGIC
        || ((q.tex0 >> 20) & 0x3Fu) != 0x13u) {
        return 0;
    }
    const uint32_t width = 1u << ((q.tex0 >> 26) & 0xFu), height = 1u << ((q.tex0 >> 30) & 0xFu);
    if (picture + 0x420u + width * height > 0x02000000u) {
        return 0;
    }
    memcpy(q.corner, G(record), sizeof(q.corner));
    if (matrix != 0) {
        float m[16];
        memcpy(m, G(matrix), sizeof(m));
        for (int k = 0; k < 4; ++k) {
            const float x = q.corner[k][0], y = q.corner[k][1], z = q.corner[k][2],
                        w = q.corner[k][3];
            for (int i = 0; i < 4; ++i) {
                q.corner[k][i] = x * m[i] + y * m[4 + i] + z * m[8 + i] + w * m[12 + i];
            }
        }
    }
    memcpy(q.rgba, G(record + 0x40u), sizeof(q.rgba));
    memcpy(q.st, G(record + 0x50u), sizeof(q.st));
    memcpy(&q.clamp, G(record + 0x70u), 8);
    memcpy(&q.tex1, G(record + 0x80u), 8);
    memcpy(&q.alpha, G(record + 0x88u), 8);
    q.clut = picture + 0x20u;
    q.pixels = picture + 0x420u;
    q.source = 1;
    q.id = 0x10000000u | ((state >> 4) & 0x0FFFFFFFu);
    deadrac_game_effect_quad(&q);
    return 1;
}

void func_L00_005B59E0(int a0, int a1, int a2, int a3) {
    if (!flight_planet_quad((gaddr)a1, (gaddr)a2, L00(FLIGHT_STATE))) {
        func_L00_005B59E0__game(a0, a1, a2, a3);
    }
}

/* The boot program's own copy: the flight a loaded game starts with. Drawn the game's way the planet
 * was as narrow as the 4:3 picture makes it. */
#define BOOT_FLIGHT_STATE 0x003289E8u

void func_0044DB58__game(gaddr a0, gaddr a1, gaddr a2, int a3);

void func_0044DB58(gaddr a0, gaddr a1, gaddr a2, int a3) {
    if (!rac4_loading_active() || !flight_planet_quad(a1, a2, BOOT_FLIGHT_STATE)) {
        func_0044DB58__game(a0, a1, a2, a3);
    }
}

/* The loading screen between levels (the flight to Dreadzone Station after a New Game): the boot
 * program's func_004F5C80 runs once a frame while it shows, and nowhere else (PCSX2: 60 calls a
 * second over the flight, none in Boot Camp). Its mobys (the planet 7683 and the ship 10086 of
 * loading pack 1, at 0x00962580 in retail) are drawn by the boot program's own MobyProc,
 * func_00470BF0, with the boot program's globals: the level copy's camera rows 0x0022C9E0, view
 * context 0x0023C640 and moby groups 0x0023FC80 are 0x00229BE0, 0x00237240 and 0x0023A880 there
 * (its instructions against level 0's copy); the draw distance word is $gp's, the same. */
#define BOOT_CAMERA_ROWS  0x00229BE0u
#define BOOT_VIEW_CONTEXT 0x00237240u
#define BOOT_MOBY_GROUPS  0x0023A880u
#define BOOT_LIST_POINTER 0x00221E20u
#define BOOT_SKY_HEADER   0x00221CF0u
#define BOOT_SKY_MATRIX   0x00323280u

void func_004F5C80__game(int a0);
int func_00470BF0__game(int a0, int a1, int a2, int a3);
void func_004DF098__game(int a0);

static unsigned g_frame = 1;
static unsigned g_loading_frame = 0;

/* The Game Settings page's 16:9 (WIDESCREEN) byte (the boot program's data, read at +0x1DEB of
 * 0x00170000 wherever the game frames its view) is the picture's shape. On, the game narrows its
 * vertical view for a television that stretches the picture to 16:9, as Going Commando's does
 * (rac2/host/cutscene_wide.c): the port's world fills the width with the game's horizontal view
 * rather than widening it again, which stretched the world, while the game's 2D keeps the 4:3
 * picture's shape (it is not drawn squeezed for the television's stretch). Off, the picture is the
 * game's 4:3, with side bars in a wider window. */
#define GAME_WIDESCREEN 0x00171DEBu

void rac4_ui_test_frame(void); /* host/ui_test.c: OPENRAC_RAC4_UI_TEST */

static void count_frames(unsigned frame) {
    rac4_ui_test_frame();
    g_frame = frame + 1;
    s_tick = frame + 1;
    if (deadrac_coop_on()) {
        /* A player's own setting in the game's memory: online both copies have the same, wide. */
        GREF(uint8_t, GAME_WIDESCREEN) = 1;
        deadrac_game_picture_4_3(0);
        deadrac_game_full_width_world_view();
        return;
    }
    /* The player's choice is the port's (game_widescreen, 16:9 by default), not the save card's:
     * the byte taking another value at boot or in the frames after a card read (a save's settings
     * arriving, made before or by another player) is put back; any other change is the player's
     * own, in Game Settings, and kept. */
    static int widescreen_seen = -1;
    static uint32_t card_reads_seen;
    static unsigned card_read_until;
    const uint32_t reads = deadrac_game_card_reads();
    if (reads != card_reads_seen) {
        card_reads_seen = reads;
        card_read_until = frame + 180;
    }
    const int byte = GREF(uint8_t, GAME_WIDESCREEN) != 0;
    if (byte != widescreen_seen) {
        if (widescreen_seen < 0 || frame <= card_read_until) {
            GREF(uint8_t, GAME_WIDESCREEN) = (uint8_t)deadrac_game_widescreen_setting();
        } else {
            deadrac_game_set_widescreen_setting(byte);
        }
        widescreen_seen = GREF(uint8_t, GAME_WIDESCREEN) != 0;
    }
    const int wide = GREF(uint8_t, GAME_WIDESCREEN) != 0;
    deadrac_game_picture_4_3(!wide);
    if (wide) {
        deadrac_game_full_width_world_view();
    }
}

void rac4_loading_install(void) {
    deadrac_game_on_frame = count_frames;
}

/* Whether the loading screen showed this frame or the last. */
int rac4_loading_active(void) {
    return g_loading_frame != 0 && g_frame - g_loading_frame <= 1;
}

void func_004F5C80(int a0) {
    g_loading_frame = g_frame;
    func_004F5C80__game(a0);
}

/* The boot program's SkyDrawShell (0x004DF098, counterpart of levels' func_L00_00669BC8 and
 * rac3-pal's func_003CE798): over the loading screen, the sky shells (stars and nebula, built into
 * BOOT_SKY_MATRIX by func_004DEBA0) are drawn natively from level 97's exported sky.glb so the
 * starfield spans the full widescreen view instead of going out as 4:3-narrowed GS packets behind
 * the widescreen ship. */
void func_004DF098(int shell) {
    if (!rac4_loading_active()) {
        func_004DF098__game(shell);
        return;
    }
    const gaddr hdr = GREF(gaddr, BOOT_SKY_HEADER);
    if (hdr == 0 || hdr + 8u > 0x02000000u || shell < 0 || shell >= GREF(int16_t, hdr + 6u)) {
        return;
    }
    deadrac_game_world_view();
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };
    memcpy(m, G(BOOT_SKY_MATRIX), sizeof(m));
    deadrac_game_sky_shell(shell, m);
    deadrac_game_draw(OPENRAC_DRAW_SKY);
}

/* The boot program's SkySpriteProc (0x004DF468): the twinkling stars round the ship's flight. */
void func_004DF468__game(void);

void func_004DF468(void) {
    if (!rac4_loading_active()) {
        func_004DF468__game();
        return;
    }
    sky_stars_to_window(GREF(gaddr, BOOT_SKY_HEADER));
}

/* The boot program's PartProc (0x00490C50): the flame and smoke the ship leaves behind it on the
 * flight between levels, some 1,800 particles, which the port never drew. The levels' copy above
 * with the boot program's addresses. */
#define BOOT_PARTICLE_POOL     0x002214E0u
#define BOOT_PARTICLE_HIGHEST  0x002214E8u
#define BOOT_PARTICLE_TEXTURES 0x002702C0u

void func_00490C50__game(void);

void func_00490C50(void) {
    if (!rac4_loading_active()) {
        func_00490C50__game();
        return;
    }
    particles_to_window(
        GREF(gaddr, BOOT_PARTICLE_POOL), GREF(int, BOOT_PARTICLE_HIGHEST), BOOT_PARTICLE_TEXTURES
    );
}

/* The boot program's MobyProc: over the loading screen, the mobys are the loading world's (level
 * 97, extracted from the pack) and drawn natively, as the levels' copy draws theirs; elsewhere the
 * game's own. */
int func_00470BF0(int a0, int a1, int a2, int a3) {
    if (!rac4_loading_active()) {
        return func_00470BF0__game(a0, a1, a2, a3);
    }
    mark_drawn_mobys_at((gaddr)a0, a2, BOOT_CAMERA_ROWS, BOOT_VIEW_CONTEXT, MOBY_MAX_DISTANCE,
                        BOOT_MOBY_GROUPS);
    /* Its list ends at a moby whose state is -1 (a2 is -1: "to the end"); no level list holds it
     * for deadrac_frame_world_mobys, so the mobys go to the frame by their count. */
    int count = a2;
    if (count < 0 && a0 != 0 && (gaddr)a0 < 0x02000000u) {
        count = 0;
        while ((gaddr)a0 + 0x100u * (gaddr)(count + 1) <= 0x02000000u && count < 4096
               && (int8_t)GREF(uint8_t, (gaddr)a0 + 0x100u * (gaddr)count + 0x20u) != -1) {
            ++count;
        }
    }
    /* Split the loading screen's 2D display list here (like rac3-pal's func_003CB6B8): the clear
     * stays under the loading world while the destination planet name text drawn afterwards stays
     * on top of the native sky and ship. */
    deadrac_game_world_view();
    deadrac_frame_anchor_at(BOOT_LIST_POINTER);
    deadrac_frame_world(OPENRAC_DRAW_MOBYS);
    deadrac_game_draw(OPENRAC_DRAW_MOBYS);
    deadrac_frame_mobys((gaddr)a0, count);
    return a1;
}
