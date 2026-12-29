/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The distance of the camera that follows a player, for the camera distance mod. */
#include <stdint.h>

#include "deadrac/coop.h"
#include "deadrac/game_host.h"
#include "deadrac/guest.h"
#include "deadrac/play_camera.h"

#define REST_CAMERAS 0x0022E010u /* 0xB0 bytes a player: the camera at rest */
#define CAMERA_BYTES 0xB0u
#define FOLLOW 0x70u /* the follow camera's data */
#define PLAYER 0x94u
#define SPRINGS 0x180u         /* in it: */
#define DISTANCE 0x2Cu         /* the arm's length now */
#define DISTANCE_SET 0x3Cu     /* a target was set this frame */
#define DISTANCE_TARGET 0x40u

#define EYE 0x30u /* where the camera is, after its three axes */
#define ORBIT_OFFSET 0xC0u /* from the point the camera turns about to its eye, in its own axes */

/* Places the camera that turns with the right stick, on foot, in vehicles and at turrets: its eye goes
 * back by an offset, which the game shortens at walls and eases out again. The offset is longer or
 * shorter for this one call, so nothing else of the game sees another one. */
float func_L00_005C2EA0__game(int camera, int eye, int pivot);

/* Keeps where the camera was put, to tell its picture from a scene's (deadrac/play_camera.h). The eye the
 * function is given is a vector in a register, no address, and the camera does not end up there. */
static float placed(int camera, float result) {
    float* kept = deadrac_play_eye[deadrac_play_eye_count++ % OPENRAC_PLAY_EYES];

    for (uint32_t i = 0; i < 3u; ++i) {
        kept[i] = GREF(float, (gaddr)camera + EYE + i * 4u);
    }
    return result;
}

float func_L00_005C2EA0(int camera, int eye, int pivot) {
    const float times = deadrac_coop_on() ? 1.0f : deadrac_game_camera_times;
    const gaddr offset = (gaddr)camera + ORBIT_OFFSET;
    float own[3];
    float result;

    if (times == 1.0f) {
        return placed(camera, func_L00_005C2EA0__game(camera, eye, pivot));
    }
    for (uint32_t i = 0; i < 3u; ++i) {
        own[i] = GREF(float, offset + i * 4u);
        GREF(float, offset + i * 4u) = own[i] * times;
    }
    result = func_L00_005C2EA0__game(camera, eye, pivot);
    for (uint32_t i = 0; i < 3u; ++i) {
        GREF(float, offset + i * 4u) = own[i];
    }
    return placed(camera, result);
}

/* The follow camera's springs, once a frame for each player: the arm's length eases to this frame's
 * target, else to the length of the camera at rest. That target is made longer or shorter, so the game
 * still eases to it, shortens the arm at walls and changes it in its own places. */
void func_L00_0058AEB0__game(gaddr camera);
void func_L00_0058AEB0(gaddr camera) {
    /* For a camera that is its own camera at rest: the length the game gave it, and the last one seen
     * here; another length now is a new one of the game's. */
    static float own[4], last[4];

    /* Online both copies of the game must hold the same: the camera is the game's own there. */
    const float times = deadrac_coop_on() ? 1.0f : deadrac_game_camera_times;
    const uint32_t player = GREF(uint32_t, camera + PLAYER);

    if (player >= 4u) {
        func_L00_0058AEB0__game(camera);
        return;
    }
    const gaddr follow = GREF(gaddr, camera + FOLLOW);
    const gaddr springs = follow + SPRINGS;
    const gaddr rest = GREF(gaddr, OPENRAC_LDATA(0, REST_CAMERAS) + player * CAMERA_BYTES + FOLLOW);
    const float now = GREF(float, springs + DISTANCE);

    if (rest == follow && now != last[player]) {
        own[player] = now;
    }
    if (GREF(int16_t, springs + DISTANCE_SET) != 0) {
        GREF(float, springs + DISTANCE_TARGET) *= times;
    } else if (rest != follow) {
        if (times != 1.0f) {
            GREF(int16_t, springs + DISTANCE_SET) = 1;
            GREF(float, springs + DISTANCE_TARGET) = GREF(float, rest + SPRINGS + DISTANCE) * times;
        }
    } else if (own[player] * times != now) {
        GREF(int16_t, springs + DISTANCE_SET) = 1;
        GREF(float, springs + DISTANCE_TARGET) = own[player] * times;
    }
    func_L00_0058AEB0__game(camera);
    last[player] = GREF(float, springs + DISTANCE);
}
