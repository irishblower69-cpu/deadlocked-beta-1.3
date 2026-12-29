/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Ratchet: Deadlocked's weather: the snow of Shaar, the motes over Sarathos and the like
 * (rac4-decomp src/overlays/shared/L00_005E1E20.c). The game's function moves a grid of cells with
 * the camera and sends the ones in view to a VU1 program of its own (microprogram 11, the boot
 * program's 0x00117B50), which the port does not run: the particles were worked out and never seen.
 *
 * The game's function still runs. This file reads the packet it has built, which is all the program
 * gets, and does the program's work on it: a number of particles in each cell, each a streak on the
 * screen from its place in the last frame's view to its place in this one's, lengthened by its width
 * at both ends. The random numbers are the VU's own, so every particle is where the console has it.
 *
 * The packet's quadwords, from HEADER: the last view's matrix (0) and this one's (4), positions in
 * 1/1024 units; the GS tag (8), which one particle uses by mistake; drift size, cell count, least brightness factor, width (9); the
 * screen's scale with the cell size (10) and its offset with the far depth (11); the colour (12); the
 * plane nothing is drawn under (13); the drift's spline weights, last and now (14, 15); the drift's
 * seed (16); then two for each cell: its centre with the particle count, and its seed.
 */
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "game_protos.h"
#include "openrac/frame.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"

/* The display list's cursor, by level 0's address, and the 8x8 texture, by level 2's. */
#define PARTICLE_LIST OPENRAC_LDATA(0, 0x00222EE0u)
#define PARTICLE_TEXTURE OPENRAC_LDATA(2, 0x003B0500u)

enum {
    CELLS = 17,        /* the first cell's quadword */
    MOST_CELLS = 490,  /* the game's pool */
    MOST_QUADWORDS = CELLS + 2 * MOST_CELLS,
    PER_PARTICLE = 6,  /* a strip's four corners, and two that join it to the next */
    STRIP = 1200 * PER_PARTICLE,
};

/* A quadword of the packet, or one of the program's registers. */
typedef union Quad {
    float f[4];
    uint32_t u[4];
} Quad;

/* A particle's place in a view: the screen's 1/16 pixels are left out, w is the depth. */
typedef struct Place {
    float x, y, w;
} Place;

/* One frame's strip while it is filled. */
typedef struct Strip {
    openrac_frame_strip_desc desc;
    float position[STRIP][3];
    float st[STRIP][2];
    uint32_t rgba[STRIP];
} Strip;

/* The next number of the VU's random register, `seed` its 23 bits as a float from 1 to 2. */
static uint32_t next_random(uint32_t seed) {
    const uint32_t bit = (seed >> 4 ^ seed >> 22) & 1;

    return ((seed << 1 ^ bit) & 0x7FFFFFu) | 0x3F800000u;
}

/* Moves a vector of four random numbers on by one: the lanes shift down, a new one comes in at w. */
static Quad next_vector(Quad v) {
    const Quad next = {.u = {v.u[1], v.u[2], v.u[3], next_random(v.u[3] ^ v.u[0])}};

    return next;
}

/* Turns a place in the world by the matrix `m`, four rows, the last one the move. */
static Quad turned(const Quad* m, const float* at) {
    Quad r;

    /* Each lane of the clip space. */
    for (int k = 0; k < 4; ++k) {
        r.f[k] = m[3].f[k] + m[0].f[k] * at[0] + m[1].f[k] * at[1] + m[2].f[k] * at[2];
    }

    return r;
}

/* Is a clip space place outside the view? */
static int outside(Quad v) {
    const float w = fabsf(v.f[3]);

    return fabsf(v.f[0]) > w || fabsf(v.f[1]) > w || fabsf(v.f[2]) > w;
}

/* The place in the world that this frame's view shows at a place of the screen, the inverse of
 * `turned` for the lanes x, y and w. 0 when the matrix has none. */
static int in_world(const Quad* m, const Quad* screen, Place p, float* out) {
    static const int lanes[3] = {0, 1, 3};
    const float clip[3] = {p.x / screen->f[0] * p.w, p.y / screen->f[1] * p.w, p.w};
    double a[3][3], b[3];

    /* The three equations: one for each lane. */
    for (int i = 0; i < 3; ++i) {
        b[i] = (double)clip[i] - m[3].f[lanes[i]];

        /* The place's three coordinates. */
        for (int k = 0; k < 3; ++k) {
            a[i][k] = m[k].f[lanes[i]];
        }
    }

    const double c0 = a[1][1] * a[2][2] - a[1][2] * a[2][1];
    const double c1 = a[1][2] * a[2][0] - a[1][0] * a[2][2];
    const double c2 = a[1][0] * a[2][1] - a[1][1] * a[2][0];
    const double det = a[0][0] * c0 + a[0][1] * c1 + a[0][2] * c2;

    /* A matrix that flattens the world has no inverse. */
    if (!(fabs(det) > 1e-12)) {
        return 0;
    }

    const double x = b[0] * c0 + b[1] * (a[0][2] * a[2][1] - a[0][1] * a[2][2])
                     + b[2] * (a[0][1] * a[1][2] - a[0][2] * a[1][1]);
    const double y = b[0] * c1 + b[1] * (a[0][0] * a[2][2] - a[0][2] * a[2][0])
                     + b[2] * (a[0][2] * a[1][0] - a[0][0] * a[1][2]);
    const double z = b[0] * c2 + b[1] * (a[0][1] * a[2][0] - a[0][0] * a[2][1])
                     + b[2] * (a[0][0] * a[1][1] - a[0][1] * a[1][0]);

    out[0] = (float)(x / det / 1024.0);
    out[1] = (float)(y / det / 1024.0);
    out[2] = (float)(z / det / 1024.0);

    return 1;
}

/* Hands the strip over and starts it again. */
static void send(Strip* s) {
    /* Nothing was in view. */
    if (s->desc.count != 0) {
        openrac_frame_strip(&s->desc);
        s->desc.count = 0;
    }
}

/* Adds one vertex to the strip. */
static void add_vertex(Strip* s, const float* at, float u, float v, uint32_t rgba) {
    const uint32_t n = s->desc.count++;

    memcpy(s->position[n], at, sizeof s->position[n]);
    s->st[n][0] = u;
    s->st[n][1] = v;
    s->rgba[n] = rgba;
}

/* Adds a streak from `from` to `to`, on the screen, of the width the first end has. */
static void add_streak(Strip* s, const Quad* view, const Quad* h, Place from, Place to, float far_alpha) {
    const float width = h[9].f[3] / from.w;
    float dx = to.x - from.x, dy = to.y - from.y;
    float per_length = 1.0f;

    /* A particle that has not moved on the screen points to the right. */
    if (dx == 0.0f && dy == 0.0f) {
        dx = 1.0f;
    } else {
        per_length = 1.0f / sqrtf(dx * dx + dy * dy);
    }

    /* Along the streak and across it, half a side long. */
    const float ax = dx * width * per_length, ay = dy * width * per_length;
    const Place corner[4] = {
        {from.x - ax - ay, from.y - ay + ax, from.w},
        {from.x - ax + ay, from.y - ay - ax, from.w},
        {to.x + ax - ay, to.y + ay + ax, to.w},
        {to.x + ax + ay, to.y + ay - ax, to.w},
    };
    /* The texture's middle is one and a half texels in; it repeats. */
    static const float st[4][2] = {{0.6875f, 0.6875f}, {1.6875f, 0.6875f}, {0.6875f, 1.6875f}, {1.6875f, 1.6875f}};
    float at[4][3];

    /* The four corners' places in the world. */
    for (int k = 0; k < 4; ++k) {
        if (!in_world(view, &h[10], corner[k], at[k])) {
            return;
        }
    }

    /* A long streak is as much fainter; none is brighter than its cell. */
    const float own = h[9].f[2] * width * per_length * 16.0f;
    const uint32_t alpha = (uint32_t)(int32_t)(own < far_alpha ? own : far_alpha) & 0xFFu;
    const uint32_t rgba = ((uint32_t)h[12].f[0] & 0xFFu) | ((uint32_t)h[12].f[1] & 0xFFu) << 8
                          | ((uint32_t)h[12].f[2] & 0xFFu) << 16 | alpha << 24;

    /* A full strip goes out first. */
    if (s->desc.count + PER_PARTICLE > STRIP) {
        send(s);
    }

    /* Twice the last corner and twice this first one join two streaks without a mark. */
    if (s->desc.count != 0) {
        const uint32_t last = s->desc.count - 1;
        float before[3];

        memcpy(before, s->position[last], sizeof before);
        add_vertex(s, before, 0.0f, 0.0f, 0);
        add_vertex(s, at[0], 0.0f, 0.0f, 0);
    }

    /* The streak itself. */
    for (int k = 0; k < 4; ++k) {
        add_vertex(s, at[k], st[k][0], st[k][1], rgba);
    }
}

/* Draws the particles of the cell at `centre`. */
static void draw_cell(Strip* s, const Quad* h, Quad centre, Quad place) {
    const Quad *last = &h[0], *now = &h[4];
    const float cell = h[10].f[3];
    const int count = (int)(centre.u[3] & 0xFFFFu);
    float corner[3], start[3];
    float height = h[13].f[3];

    /* The cell's corner less one side: the random numbers run from 1 to 2. */
    for (int k = 0; k < 3; ++k) {
        corner[k] = centre.f[k] - 1.5f * cell;
        start[k] = corner[k] - 1.5f * h[9].f[0];
        height += corner[k] * h[13].f[k];
    }

    /* A cell fades out over the last hundred units of depth. */
    const Quad middle = turned(last, centre.f);
    float fade = (middle.f[3] - h[11].f[3]) * -0.01f;

    fade = fade < 1.0f ? fade : 1.0f;
    fade = fade > 0.0f ? fade : 0.0f;

    /* Four numbers of the drift's row at a time, one further for each particle. */
    Quad drift[4] = {h[16]};

    /* The next three. */
    for (int k = 1; k < 4; ++k) {
        drift[k] = next_vector(drift[k - 1]);
    }

    /* Each particle has the place of the row's next four numbers. */
    for (int n = 0; n < count; ++n) {
        float from[3], to[3], over = height;

        /* Its place in the last frame and in this one: the same, with the drift's curve moved on. */
        for (int k = 0; k < 3; ++k) {
            float before = 0.0f, after = 0.0f;

            /* The curve's four points. */
            for (int i = 0; i < 4; ++i) {
                before += drift[i].f[k] * h[14].f[i];
                after += drift[i].f[k] * h[15].f[i];
            }

            from[k] = start[k] + cell * (place.f[k] + before);
            to[k] = start[k] + cell * (place.f[k] + after);
            over += place.f[k] * cell * h[13].f[k];
        }

        /* The third particle's streak starts at the wrong height, as on the console: the program loads
         * the GS tag into the register that still holds the particle's last place, and only that
         * place's z is yet to be used. Its streak is long and all but invisible, or not in view. */
        if (n == 2) {
            from[2] = start[2] + cell * h[8].f[2];
        }

        const Quad a = turned(last, from), b = turned(now, to);

        /* Only a particle over the plane and inside both views is drawn. */
        if (over > 0.0f && !outside(a) && !outside(b)) {
            const Place first = {a.f[0] * h[10].f[0] / a.f[3], a.f[1] * h[10].f[1] / a.f[3], a.f[3]};
            const Place second = {b.f[0] * h[10].f[0] / b.f[3], b.f[1] * h[10].f[1] / b.f[3], b.f[3]};

            add_streak(s, now, h, first, second, h[12].f[3] * fade);
        }

        place = next_vector(place);
        memmove(&drift[0], &drift[1], 3 * sizeof drift[0]);
        drift[3] = next_vector(drift[2]);
    }
}

/* The strip's image and material: the texture's star, blended by its alpha and tested against the
 * world's depth, which it leaves as it is (TEST_1 0x73001, ALPHA_1 0x44, TEX1_1 0x6D). */
static void set_up(Strip* s) {
    openrac_material* m = &s->desc.material;

    memset(&s->desc, 0, sizeof s->desc);
    s->desc.position = &s->position[0][0];
    s->desc.st = &s->st[0][0];
    s->desc.rgba = s->rgba;
    s->desc.image.pixels = PARTICLE_TEXTURE;
    s->desc.image.width = 8;
    s->desc.image.height = 8;
    s->desc.image.bits = 32;
    m->source_k = 1;
    m->dest_k = -1;
    m->dest_m = 1;
    m->weight = OPENRAC_MATERIAL_WEIGHT_SOURCE_ALPHA;
    m->depth_test = OPENRAC_MATERIAL_DEPTH_NEARER;
    m->alpha_test = OPENRAC_MATERIAL_TEST_NEVER;
    m->alpha_fail = OPENRAC_MATERIAL_FAIL_RGB;
    m->combine = OPENRAC_MATERIAL_MODULATE;
    m->writes = OPENRAC_MATERIAL_WRITE_COLOUR;
    m->flags = OPENRAC_MATERIAL_BLEND | OPENRAC_MATERIAL_TEXTURE_ALPHA | OPENRAC_MATERIAL_LINEAR_MAG
               | OPENRAC_MATERIAL_LINEAR_MIN | OPENRAC_MATERIAL_REPEAT_S | OPENRAC_MATERIAL_REPEAT_T;
}

/* Finds the packet the game has put between `from` and `to` of its display list and copies its
 * quadwords, in the order of VU1's memory, to `out`. Returns how many there are, 0 for no packet. */
static int read_packet(gaddr from, gaddr to, Quad* out) {
    /* The GS settings come first; the packet starts with STCYCL and an UNPACK. */
    while (from < to && !(GREF(uint32_t, from + 8) == 0x01000404u && GREF(uint8_t, from + 15) == 0x6Cu)) {
        from += 16;
    }

    int most = 0;

    /* Each piece: a word that names its place and size, then its quadwords. */
    for (gaddr at = from + 12; at < to && GREF(uint8_t, at + 3) == 0x6Cu;) {
        const uint32_t code = GREF(uint32_t, at);
        const int place = (int)(code & 0x3FFu), n = (int)(code >> 16 & 0xFFu);

        /* A piece past the pool's size is not the game's. */
        if (place + n > MOST_QUADWORDS || at + 4 + 16u * (gaddr)n > to) {
            return 0;
        }

        memcpy(&out[place], G(at + 4), 16u * (size_t)n);
        most = place + n > most ? place + n : most;
        at += 16u * (gaddr)(n + 1);
    }

    return most;
}

/* Moves the falling particles and draws them. Returns what the game's function leaves, as its
 * translated assembly does; no caller reads it. */
int func_L00_005E1E20(void) {
    const gaddr from = GREF(gaddr, PARTICLE_LIST);

    /* The game's own function, which moves the cells and builds the packet. */
    const int result = func_L00_005E1E20__game();

    /* Without the native window the game's packet is all there is to do. */
    if (!openrac_frame_native()) {
        return result;
    }

    static Quad packet[MOST_QUADWORDS];
    static Strip strip;
    const gaddr to = GREF(gaddr, PARTICLE_LIST);
    const int size = to > from && to < openrac_guest_ram_size ? read_packet(from, to, packet) : 0;

    /* No cell is in view. */
    if (size <= CELLS) {
        return result;
    }

    int cells = (int)packet[9].u[1];

    /* The packet holds as many cells as it says. */
    if (cells > (size - CELLS) / 2) {
        cells = (size - CELLS) / 2;
    }

    set_up(&strip);
    openrac_frame_anchor_at(PARTICLE_LIST);

    /* Every cell's particles, in the game's order. */
    for (int n = 0; n < cells; ++n) {
        draw_cell(&strip, packet, packet[CELLS + 2 * n], packet[CELLS + 2 * n + 1]);
    }

    send(&strip);

    return result;
}
