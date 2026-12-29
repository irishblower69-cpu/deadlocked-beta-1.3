/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Ratchet: Deadlocked's open water: the rivers, seas and pools whose water is a plane at one height
 * (Sarathos's river and most of the levels; rac4-decomp src/overlays/shared/L02_003C56E8.c is the
 * update that lists the draw callback func_L02_003C6480). The callback sends a grid to a VU1 program
 * of its own (microprogram 10, the boot program's 0x00116210), which the port does not run, so all of
 * this water was missing, with nothing in the log.
 *
 * It is Up Your Arsenal's open water with other addresses: the same fields of the same record, waves,
 * fog line and packet (the callback's C against rac3-decomp's). This file is rac3-pal's
 * host/water_plane.c, where the grid, the two layers and what the VU1 program does are explained,
 * with Deadlocked's globals and texture table. What differs here: the record is at the moby's +0xAC;
 * the textures are read straight from the table the getter func_00448F98 uses; there is no way
 * through the GS strip routine, the game's own code runs when the window does not draw natively; and
 * water that cannot be drawn says so in the log, once a level. The program's test for the far plane,
 * which rac3-pal's file leaves out, is here too (past_far_plane). Checked against the program itself,
 * run in a VU1 emulator on the memory of levels 2, 4, 5, 6, 8, 10 and 13.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game_protos.h"
#include "deadrac/frame.h"
#include "deadrac/game_host.h"
#include "deadrac/guest.h"

/* The game's own draw callback, which sends the grid to VU1. */
void func_L02_003C6480__game(int moby);

/* Level 2's globals, the ones the callback and its set-up read, in the loaded level: the camera's
 * place (its axes from +0x20, the second one negated in the mirrored view), the view context (+0xB0,
 * +0xB4 the half-angle tangents), the frame count, the row step, the slope factor
 * (func_L02_003C5F10), the waves' amplitudes summed and the wave table (func_L02_003C58D8), the fog
 * line (func_L02_003C5FD0) and the display list's cursor. */
#define L02(a) OPENRAC_LDATA(2, (gaddr)(a))
#define WATER_CAMERA L02(0x0022CD40u)
#define WATER_MATRIX L02(0x0022CD00u) /* the world, around the eye, to the clip space */
#define WATER_CONTEXT L02(0x0023C9C0u)
#define WATER_FRAME L02(0x0021DDB8u)
#define WATER_MIRROR L02(0x0021DE31u)
#define WATER_ROW_STEP L02(0x00220A48u)
#define WATER_SHADE L02(0x0022358Cu)
#define WATER_WAVE_REACH L02(0x00223594u)
#define WATER_FOG_NEAR L02(0x00223598u)
#define WATER_FOG_FAR L02(0x0022359Cu)
#define WATER_FOG_SLOPE L02(0x002235A0u)
#define WATER_FOG_OFFSET L02(0x002235A4u)
#define WATER_WAVES L02(0x0038CED0u)
#define WATER_LIST L02(0x00223210u)
/* The effect textures (level 2's copy of func_00448F98, 0x004FCEE0): 16 bytes each, the pixels and
 * the palette in 64-byte units from the base at EFFECT_BASE_WORD. */
#define EFFECT_TABLE L02(0x0023D4C0u)
#define EFFECT_BASE_WORD L02(0x0022250Cu)
#define CURRENT_LEVEL 0x0021DE10u

/* The wave table's shape, the grid's size and the texture indices the callback uses. */
enum {
    WAVES = 8,
    WAVE_SIZE = 0x1C,
    SIDE = 32, /* points either side of a row's centre */
    COLUMNS = 2 * SIDE + 1,
    STRIP = 2 * COLUMNS, /* a strip joins two rows */
    ROWS = 50 + 50 + 5,
    WHITE_TEXTURE = 0x16,
    EFFECT_FIRST = 0x62, /* the callback's index base for func_00448F98 */
};

/* The callback's time: the frame count in seconds, at 60 a second. */
static const float kSecondsPerFrame = 0.016666668f;
static const float kPi = 3.14159265f;

/* One wave of the table: the parts of its record the height sum needs. */
typedef struct Wave {
    float amplitude, phase, kx, ky, speed;
} Wave;

/* A point or a direction in the world. */
typedef struct Vec3 {
    float x, y, z;
} Vec3;

/* Reads the float at `at` in guest memory. */
static float f32_at(gaddr at) {
    float v;

    memcpy(&v, G(at), sizeof v);
    return v;
}

/* Reads the three floats from `at` as a vector. */
static Vec3 vec_at(gaddr at) {
    Vec3 v = {f32_at(at), f32_at(at + 4), f32_at(at + 8)};

    return v;
}

/* Returns the sum of two vectors. */
static Vec3 add(Vec3 a, Vec3 b) {
    Vec3 r = {a.x + b.x, a.y + b.y, a.z + b.z};

    return r;
}

/* Returns `a` less `b`. */
static Vec3 sub(Vec3 a, Vec3 b) {
    Vec3 r = {a.x - b.x, a.y - b.y, a.z - b.z};

    return r;
}

/* Returns `a` times `s`. */
static Vec3 scale(Vec3 a, float s) {
    Vec3 r = {a.x * s, a.y * s, a.z * s};

    return r;
}

/* Returns the dot product of two vectors. */
static float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

/* Returns the length of a vector. */
static float length(Vec3 a) {
    return sqrtf(dot(a, a));
}

/* Returns nonzero when all three lanes are finite. */
static int finite3(Vec3 a) {
    return isfinite(a.x) && isfinite(a.y) && isfinite(a.z);
}

/* A direction in the view (x forward) in the world: the view block's axes as rows. */
static Vec3 to_world(const Vec3* axes, float x, float y, float z) {
    return add(add(scale(axes[0], x), scale(axes[1], y)), scale(axes[2], z));
}

/* Reads the level's eight waves into `waves`. 0 when the table holds junk. */
static int read_waves(Wave* waves) {
    const gaddr table = WATER_WAVES;

    /* The table's records are WAVE_SIZE bytes apart. */
    for (int i = 0; i < WAVES; ++i) {
        const gaddr at = table + (gaddr)(i * WAVE_SIZE);

        Wave w =
            {f32_at(at + 0x00),
             f32_at(at + 0x0C),
             f32_at(at + 0x10),
             f32_at(at + 0x14),
             f32_at(at + 0x18)};

        /* Junk in any wave means the table is not filled yet, so the water is drawn flat (assumed).
         */
        if (!isfinite(w.amplitude) || !isfinite(w.phase) || !isfinite(w.kx) || !isfinite(w.ky)
            || !isfinite(w.speed) || fabsf(w.amplitude) > 16.0f) {
            return 0;
        }

        waves[i] = w;
    }

    return 1;
}

/* Where a row is and how much of the waves it keeps. */
typedef struct Row {
    float distance;            /* from the first row, in unit rows */
    float keep_low, keep_high; /* waves 0-3, 4-7 */
} Row;

/* Fills `rows` with the grid's rows, near to far, and returns how many there are. */
static int make_rows(Row* rows) {
    int n = 0;
    float distance = 0.0f;

    /* 50 rows a unit apart, all waves, 4-7 fading; 50 two apart, 0-3 fading; 5 flat, 200 apart */
    for (int r = 0; r < 50; ++r, ++n, distance += 1.0f) {
        rows[n] = (Row){distance, 1.0f, (float)(50 - r) / 50.0f};
    }

    /* The next 50 rows, two units apart, where waves 0 to 3 fade. */
    for (int r = 0; r < 50; ++r, ++n, distance += 2.0f) {
        rows[n] = (Row){distance, (float)(50 - r) / 50.0f, 0.0f};
    }

    /* The last 5 rows, 200 units apart and flat, reach the horizon. */
    for (int r = 0; r < 5; ++r, ++n, distance += 200.0f) {
        rows[n] = (Row){distance, 0.0f, 0.0f};
    }

    return n;
}

/* One vertex of the grid, with what each layer draws it with. */
typedef struct Point {
    float position[3];
    float surface_st[2];
    float reflection_st[2];
    uint32_t surface_rgba;
} Point;

/* What every point of one frame's grid shares: the view, the colours and the waves. */
typedef struct Plane {
    Vec3 eye;
    float height; /* the grid's plane */
    float time;
    Vec3 forward;      /* the view's horizontal forward axis (n1, -n0) */
    float shade;       /* 0x001E00D4 */
    uint8_t colour[3]; /* the surface's, +0x30..+0x32 */
    int untextured_surface;
    float surface_repeat; /* +0x24 */
    float scroll[2];      /* the surface's ST at the first row's centre */
    Vec3 centre;
    int wave_count;
    Wave waves[WAVES];
} Plane;

/* A colour channel as a byte: its fraction dropped, as the program does, held within 0 to 255. */
static uint8_t colour_byte(float v) {
    return (uint8_t)(v <= 0.0f ? 0.0f : v >= 255.0f ? 255.0f : v);
}

/* Works out the grid point at (x, y) on `row`: its height, the surface's ST and colour, and the
 * reflection's ST. */
static void point_at(const Plane* p, const Row* row, float x, float y, Point* out) {
    float h = 0.0f, gx = 0.0f, gy = 0.0f;

    /* Sum the waves' heights and slopes at this place in the world. */
    for (int i = 0; i < p->wave_count; ++i) {
        const float keep = i < 4 ? row->keep_low : row->keep_high;

        /* A wave this row has faded out adds nothing. */
        if (keep <= 0.0f) {
            continue;
        }

        const Wave* w = &p->waves[i];
        const float theta = w->kx * x + w->ky * y + w->speed * p->time + w->phase;
        const float a = w->amplitude * keep;

        h += a * sinf(theta);
        const float c = a * cosf(theta);

        gx += c * w->kx;
        gy += c * w->ky;
    }

    out->position[0] = x;
    out->position[1] = y;
    out->position[2] = p->height + h;

    /* the surface: the world mapping (u along -y, v along x), scrolled */
    out->surface_st[0] = p->scroll[0] - (y - p->centre.y) / p->surface_repeat;
    out->surface_st[1] = p->scroll[1] + (x - p->centre.x) / p->surface_repeat;
    const float shade = 1.0f - p->shade * (gx * p->forward.x + gy * p->forward.y);
    float rgb[3];

    /* Each channel of the surface's colour is shaded by the slope. */
    for (int k = 0; k < 3; ++k) {
        rgb[k] = (float)p->colour[k] * shade;

        /* With no texture of its own the surface is drawn with the white one. */
        if (p->untextured_surface) {
            rgb[k] *= 0.5f; /* the white texture doubles a colour (0x80 is 1.0) */
        }
    }

    out->surface_rgba = (uint32_t)colour_byte(rgb[0]) | (uint32_t)colour_byte(rgb[1]) << 8
                        | (uint32_t)colour_byte(rgb[2]) << 16 | 0x80u << 24;

    /* the reflection: the ray from the eye reflected by the waves' normal, in a paraboloid map
     * (the program's S, T, Q). The eye's height is over the plane, not the wave. */
    const Vec3 e = {p->eye.x - x, p->eye.y - y, p->eye.z - p->height};
    const Vec3 n = {-gx, -gy, 1.0f};
    const float en = dot(e, n), slope = gx * gx + gy * gy;
    const Vec3 r = sub(scale(n, en), scale(e, 0.5f * (1.0f + slope)));
    const float q = 2.0f * (length(r) + r.z);

    /* A ray straight down has no place in the map, so it takes the zenith. */
    if (q > 1e-6f && isfinite(q)) {
        out->reflection_st[0] = r.x / q;
        out->reflection_st[1] = r.y / q;
    } else {
        out->reflection_st[0] = out->reflection_st[1] = 0.0f;
    }
}

/* Is a row past the far plane? The program tests the point a quarter of a unit over the row's centre
 * before each row, and draws neither that row nor the ones behind it. */
static int past_far_plane(Vec3 centre, Vec3 eye) {
    const Vec3 at = scale(sub(centre, eye), 1024.0f);
    const gaddr m = WATER_MATRIX;
    const float up = at.z + 0.25f * 1024.0f;
    const float z = at.x * f32_at(m + 0x08) + at.y * f32_at(m + 0x18) + up * f32_at(m + 0x28) + f32_at(m + 0x38);
    const float w = at.x * f32_at(m + 0x0C) + at.y * f32_at(m + 0x1C) + up * f32_at(m + 0x2C) + f32_at(m + 0x3C);

    return z > fabsf(w);
}

/* How many times the window's view is wider than the game's (the picture wider than 4:3, and the
 * player's Field of View), returned, and taller (the Field of View alone), in `taller`. */
static float view_opened(float* taller) {
    const float opened = deadrac_game_view_opened();

    *taller = opened;

    return deadrac_game_picture_wider() * opened;
}

/* The callback's set-up: the first row's centre, the steps and the widening, as the console
 * works them out from the view (func_L02_00310838 up to its parameter block). 0 when the plane
 * is not in view. */
static int frame_grid(
    gaddr view,
    gaddr context,
    float plane,
    float wave_reach,
    float row_unit,
    Vec3* centre,
    Vec3* column_step,
    Vec3* row_step,
    float* widen,
    Vec3* forward
) {
    const Vec3 eye = vec_at(view);
    Vec3 axes[3] = {vec_at(view + 0x20), vec_at(view + 0x30), vec_at(view + 0x40)};

    /* The mirrored view has the view block's second axis negated. */
    if (GREF(uint8_t, WATER_MIRROR) != 0) {
        axes[1] = scale(axes[1], -1.0f);
    }

    /* A view block with junk in it gives no grid. */
    if (!finite3(eye) || !finite3(axes[0]) || !finite3(axes[1]) || !finite3(axes[2])) {
        return 0;
    }

    float cur = plane;

    /* Nothing is drawn while the camera is under the water. */
    if (eye.z <= cur) {
        return 0; /* under the water */
    }

    /* The grid's plane is half a unit under the camera at most. */
    if (eye.z <= cur + 0.5f) {
        cur = eye.z - 0.5f;
    }

    cur += wave_reach;
    /* the view's half-angle tangents, opened to the view the window shows */
    float taller;
    const float wider = view_opened(&taller);
    const float tan_x = f32_at(context + 0xB0) * wider, tan_y = f32_at(context + 0xB4) * taller;

    /* the roll in eighths (func_0038D160: the angle of (+0x188, +0x178), 0 upright) */
    const float roll = atan2f(axes[1].z, axes[2].z);
    const int k = (int)(roll * 1.2732395f + 8.0f) & 7;
    float n1 = axes[0].x, n0 = -axes[0].y;
    const float l = sqrtf(n1 * n1 + n0 * n0);

    /* A view looking straight up or down has no horizontal forward axis. */
    if (!(l > 1e-6f)) {
        return 0;
    }

    n1 /= l;
    n0 /= l;

    /* the corner ray, down onto the plane (raised by the waves' reach) */
    static const float corner_y[8] = {-1, -1, -1, -1, 1, 1, 1, 1};
    static const float corner_z[8] = {-1, -1, 1, 1, 1, 1, -1, -1};
    const Vec3 ray = to_world(axes, 1.0f, corner_y[k] * tan_x, corner_z[k] * tan_y);

    /* A corner ray that does not point down never reaches the plane. */
    if (!(ray.z < 0.0f)) {
        return 0;
    }

    const Vec3 start = add(eye, scale(ray, (cur - eye.z) / ray.z));
    /* the side plane of the view it runs to */
    Vec3 side_normal;

    /* Each eighth of roll runs the bottom line to a different side plane of the view. */
    switch (k) {
        case 0:
        case 3:
            side_normal = to_world(axes, tan_x, -1.0f, 0.0f);
            break;
        case 1:
        case 6:
            side_normal = to_world(axes, tan_y, 0.0f, -1.0f);
            break;
        case 2:
        case 5:
            side_normal = to_world(axes, tan_y, 0.0f, 1.0f);
            break;
        default:
            side_normal = to_world(axes, tan_x, 1.0f, 0.0f);
            break;
    }

    const Vec3 across = {n0, n1, 0.0f};
    const float meet = dot(side_normal, across);

    /* A line parallel to the side plane never meets it. */
    if (!(fabsf(meet) > 1e-9f)) {
        return 0;
    }

    const Vec3 end = add(start, scale(across, dot(side_normal, sub(eye, start)) / meet));
    float d = length(sub(end, start));
    Vec3 middle = scale(add(start, end), 0.5f);

    /* how the view widens: the line's length at its depth and 650 units further */
    const float near_depth = dot(sub(middle, eye), axes[0]);
    const Vec3 ahead = {n1 * 650.0f, -n0 * 650.0f, 0.0f};
    const float far_depth = dot(add(sub(middle, eye), ahead), axes[0]);
    const float far_length = d * far_depth / near_depth;

    /* The column step is the line's length over 64, at least 0.5. */
    if (d < 32.0f) {
        d = 32.0f;
    }

    *widen = (far_length - d) * row_unit / ((far_depth - near_depth) * d);
    middle.z -= wave_reach;

    /* A grid that came out as junk is not drawn. */
    if (!finite3(middle) || !isfinite(*widen)) {
        return 0;
    }

    *centre = middle;
    *column_step = scale(across, d * 0.015625f);

    /* the rows' direction: the view's horizontal forward, from the axis the roll leaves level */
    Vec3 f;

    /* The roll's eighth decides which view axis lies level, and so where the rows go. */
    switch (k) {
        case 0:
        case 7:
            f = (Vec3){axes[1].y, -axes[1].x, 0.0f};
            break;
        case 1:
        case 2:
            f = (Vec3){-axes[2].y, axes[2].x, 0.0f};
            break;
        case 3:
        case 4:
            f = (Vec3){-axes[1].y, axes[1].x, 0.0f};
            break;
        default:
            f = (Vec3){axes[2].y, -axes[2].x, 0.0f};
            break;
    }

    const float fl = sqrtf(f.x * f.x + f.y * f.y);

    /* An axis with no horizontal part gives the rows no direction. */
    if (!(fl > 1e-6f)) {
        return 0;
    }

    *row_step = scale(f, row_unit / fl);
    *forward = (Vec3){n1, -n0, 0.0f};

    return 1;
}

/* Notes in the log that this level's water is not drawn and why, once for each level. */
static void water_missing(const char* why) {
    static int told = -1;
    const int level = GREF(int32_t, CURRENT_LEVEL);
    char line[160];

    /* The same level said so before. */
    if (told == level) {
        return;
    }

    told = level;
    snprintf(line, sizeof line, "Deadlocked water, level %d: not drawn: %s", level, why);
    deadrac_game_warn(line);
}

/* Effect texture `n` of the loaded level, as the game keeps it. 0 when the table has none there. */
static int effect_image(int n, deadrac_game_ui_image* out) {
    /* A number past what the levels carry names no texture. */
    if (n < 0 || n > 255) {
        return 0;
    }

    const gaddr e = EFFECT_TABLE + 16u * (gaddr)n;
    const gaddr base = GREF(gaddr, EFFECT_BASE_WORD);
    const unsigned log2_width = GREF(uint8_t, e + 0xCu);
    const unsigned log2_height = GREF(uint8_t, e + 0xDu);
    const int format = GREF(int16_t, e + 0xEu);

    /* Only the two palette formats are effect textures; a base of 0 means no table is loaded. */
    if (base == 0 || base >= 0x02000000u || log2_width > 10 || log2_height > 10
        || (format != 0x13 && format != 0x14)) {
        return 0;
    }

    memset(out, 0, sizeof *out);
    out->pixels = base + 64u * (gaddr)GREF(uint16_t, e + 8u);
    out->palette = base + 64u * (gaddr)GREF(uint16_t, e + 0xAu);
    out->width = (uint16_t)(1u << log2_width);
    out->height = (uint16_t)(1u << log2_height);
    out->bits = format == 0x14 ? 4 : 8;
    out->swizzled = format == 0x14 ? 0 : 1;

    return 1;
}

/* The two layers' native materials (docs/port/TEXTURES.md section 4), from the state this routine
 * itself gives the GS above: the surface blends by its FIX (mix, or added when pv[0x39] is set), tests
 * depth against the world and writes it; the reflection mixes by its FIX over the world, tested
 * and never written (its alpha test fails every pixel to the frame buffer only). Both are
 * bilinear, repeated, the surface through a mip chain the window makes. */
static void layer_material(deadrac_material* m, int surface, uint8_t fix, int additive) {
    memset(m, 0, sizeof *m);
    m->source_k = 1;
    m->source_m = 0;
    m->dest_k = additive ? 0 : -1;
    m->dest_m = 1;
    m->weight = OPENRAC_MATERIAL_WEIGHT_CONSTANT;
    m->constant = fix;
    m->depth_test = OPENRAC_MATERIAL_DEPTH_NEARER_OR_EQUAL;
    m->combine = OPENRAC_MATERIAL_MODULATE;
    m->writes = OPENRAC_MATERIAL_WRITE_COLOUR;
    m->flags = OPENRAC_MATERIAL_BLEND | OPENRAC_MATERIAL_TEXTURE_ALPHA | OPENRAC_MATERIAL_LINEAR_MAG
               | OPENRAC_MATERIAL_LINEAR_MIN | OPENRAC_MATERIAL_REPEAT_S
               | OPENRAC_MATERIAL_REPEAT_T;

    /* The surface writes depth through a mip chain; the reflection's alpha test sends colour only.
     */
    if (surface) {
        m->alpha_test = OPENRAC_MATERIAL_TEST_ALWAYS;
        m->flags |= OPENRAC_MATERIAL_DEPTH_WRITE | OPENRAC_MATERIAL_MIPMAP;
    } else {
        m->alpha_test = OPENRAC_MATERIAL_TEST_NEVER;
        m->alpha_fail = OPENRAC_MATERIAL_FAIL_COLOUR;
    }
}

/* The water plane's draw callback: its argument the moby, its record at +0xAC. */
void func_L02_003C6480(int moby) {
    /* Without the native window the game sends its grid as it always did. */
    if (!deadrac_frame_native()) {
        func_L02_003C6480__game(moby);
        return;
    }

    const gaddr vars = GREF(gaddr, (gaddr)moby + 0xACu);

    /* A moby with no record, or one too near the end of guest memory, has nothing to read. */
    if (vars == 0 || vars >= deadrac_guest_ram_size - 0x70u) {
        water_missing("its record is not there");
        return;
    }

    const uint8_t* pv = G(vars);
    const gaddr view = WATER_CAMERA, context = WATER_CONTEXT;
    Plane p;

    memset(&p, 0, sizeof p);
    const float plane = f32_at(vars + 0x4C);
    const float row_unit = f32_at(WATER_ROW_STEP), reach = f32_at(WATER_WAVE_REACH);

    /* Junk in the plane's height or the level's globals means no water this frame. */
    if (!isfinite(plane) || !isfinite(row_unit) || !(row_unit > 0.0f) || !isfinite(reach)) {
        water_missing("its height or its waves are not numbers");
        return;
    }

    Vec3 column_step, row_step;
    float widen;

    /* Nothing is drawn when the plane is not in view. */
    if (!frame_grid(
            view,
            context,
            plane,
            reach,
            row_unit,
            &p.centre,
            &column_step,
            &row_step,
            &widen,
            &p.forward
        )) {
        return;
    }

    p.eye = vec_at(view);
    p.height = p.centre.z;
    p.time = (float)GREF(int32_t, WATER_FRAME) * kSecondsPerFrame;
    p.wave_count = read_waves(p.waves) ? WAVES : 0;
    p.shade = f32_at(WATER_SHADE);

    /* A slope factor that is junk leaves the surface unshaded. */
    if (!isfinite(p.shade)) {
        p.shade = 0.0f;
    }

    memcpy(p.colour, pv + 0x30, 3);

    /* the surface's mapping: one repeat every +0x24 units, scrolled +0x2C units a second towards
     * +0x28 degrees (the callback's 0x130 and 0x134) */
    p.surface_repeat = f32_at(vars + 0x24);

    /* A repeat near 0 or junk would spread the texture's ST without end; one unit stands in. */
    if (!(fabsf(p.surface_repeat) > 1e-3f) || !isfinite(p.surface_repeat)) {
        p.surface_repeat = 1.0f;
    }

    const float angle = f32_at(vars + 0x28) * (kPi / 180.0f), speed = f32_at(vars + 0x2C);
    const float drift = isfinite(angle) && isfinite(speed) ? p.time * speed : 0.0f;
    const float su = (-p.centre.y + drift * sinf(angle)) / p.surface_repeat;
    const float sv = (p.centre.x - drift * cosf(angle)) / p.surface_repeat;

    p.scroll[0] = su - floorf(su);
    p.scroll[1] = sv - floorf(sv);

    const int32_t surface_texture = GREF(int32_t, vars + 0x00);
    const int32_t reflection_texture = GREF(int32_t, vars + 0x04);

    p.untextured_surface = surface_texture < 0;

    static Row rows[ROWS];
    int row_count = make_rows(rows);

    static Point grid[ROWS][COLUMNS];

    /* Each row's points, its column step widened with its distance as the view widens. */
    for (int r = 0; r < row_count; ++r) {
        const Vec3 base = add(p.centre, scale(row_step, rows[r].distance));

        /* The water ends at the far plane. */
        if (past_far_plane(base, p.eye)) {
            row_count = r;
            break;
        }

        const Vec3 step = scale(column_step, 1.0f + widen * rows[r].distance);

        /* From one end of the row to the other, the centre included. */
        for (int j = -SIDE; j <= SIDE; ++j) {
            const Vec3 at = add(base, scale(step, (float)j));

            point_at(&p, &rows[r], at.x, at.y, &grid[r][j + SIDE]);
        }
    }

    deadrac_game_ui_image reflection_image, surface_image;

    /* Both layers' pictures, the white one for a layer that has none. */
    if (!effect_image(
            reflection_texture >= 0 ? reflection_texture + EFFECT_FIRST : WHITE_TEXTURE,
            &reflection_image
        )
        || !effect_image(
            surface_texture >= 0 ? surface_texture + EFFECT_FIRST : WHITE_TEXTURE, &surface_image
        )) {
        water_missing("its pictures are not loaded");
        return;
    }

    static float positions[STRIP][3];
    static float uvs[STRIP][2];
    static uint32_t colours[STRIP];

    uint32_t reflection_rgba =
        (uint32_t)pv[0x34] | (uint32_t)pv[0x35] << 8 | (uint32_t)pv[0x36] << 16 | 0x80u << 24;

    /* The white texture doubles a colour, so with no reflection texture the colour is halved. */
    if (reflection_texture < 0) {
        reflection_rgba = (uint32_t)(pv[0x34] >> 1) | (uint32_t)(pv[0x35] >> 1) << 8
                          | (uint32_t)(pv[0x36] >> 1) << 16 | 0x80u << 24;
    }

    deadrac_frame_strip_desc desc;

    memset(&desc, 0, sizeof desc);
    desc.position = &positions[0][0];
    desc.st = &uvs[0][0];
    desc.rgba = colours;
    desc.count = STRIP;
    desc.flags = OPENRAC_STRIP_LIQUID | OPENRAC_STRIP_FOG;
    desc.fog[0] = f32_at(WATER_FOG_SLOPE);
    desc.fog[1] = f32_at(WATER_FOG_OFFSET);
    desc.fog[2] = f32_at(WATER_FOG_FAR);
    desc.fog[3] = f32_at(WATER_FOG_NEAR);
    desc.fog_colour = (uint32_t)pv[0x3A] | (uint32_t)pv[0x3B] << 8 | (uint32_t)pv[0x3C] << 16;

    /* The strips go into the level's display list, where the callback is. */
    deadrac_frame_anchor_at(WATER_LIST);

    /* each pair of rows: the reflection, then the surface over it */
    for (int r = 1; r < row_count; ++r) {
        /* The reflection first, then the surface over it. */
        for (int layer = 0; layer < 2; ++layer) {
            /* Each column gives two vertices, so the strip zigzags between the two rows. */
            for (int j = 0; j < COLUMNS; ++j) {
                /* The nearer row's point first, then the farther row's. */
                for (int side = 0; side < 2; ++side) {
                    const Point* v = &grid[r - 1 + side][j];
                    const int n = 2 * j + side;

                    memcpy(positions[n], v->position, sizeof positions[n]);
                    memcpy(uvs[n], layer ? v->surface_st : v->reflection_st, sizeof uvs[n]);
                    colours[n] = layer ? v->surface_rgba : reflection_rgba;
                }
            }

            layer_material(
                &desc.material, layer, (uint8_t)(layer ? pv[0x33] : pv[0x37]), layer && pv[0x39]
            );
            desc.image = layer ? surface_image : reflection_image;

            /* A strip the window does not take leaves a hole in the water. */
            if (!deadrac_frame_strip(&desc)) {
                water_missing("the renderer refused a strip");
                return;
            }
        }
    }
}
