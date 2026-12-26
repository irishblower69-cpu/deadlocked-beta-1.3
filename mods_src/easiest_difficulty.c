/* Holds the difficulty at Couch Potato, the game's easiest. Turning it off puts the player's own back. */
#include "rac4/mod_api.h"

#define DIFFICULTY 0x0021DF64u
#define DIFFICULTY_OF_LEVEL 0x0021DD28u

static const Rac4HostApi* api;
static int held;
static int32_t own;

static void on_player_tick(void* event_data, void* user_data) {
    const int32_t easiest = 0;
    int32_t now;

    (void)event_data;
    (void)user_data;
    if (!api->read_guest(DIFFICULTY, &now, sizeof now)) {
        return;
    }
    /* The player's own: what was there first, and whatever a menu or a save puts there later. */
    if (!held || now != easiest) {
        own = now;
        held = 1;
    }
    api->write_guest(DIFFICULTY, &easiest, sizeof easiest);
    api->write_guest(DIFFICULTY_OF_LEVEL, &easiest, sizeof easiest);
}

static void on_toggle(int on) {
    if (!on && held) {
        api->write_guest(DIFFICULTY, &own, sizeof own);
        api->write_guest(DIFFICULTY_OF_LEVEL, &own, sizeof own);
    }
    held = 0;
}

static const Rac4ModInfo info = {
    RAC4_MOD_ABI_VERSION, "Easiest difficulty", "1.0", NULL, "Difficulty", 0, on_toggle};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
