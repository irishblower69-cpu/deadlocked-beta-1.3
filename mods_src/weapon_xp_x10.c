/* Weapons learn ten times as fast. */
#include "gains.h"
#include "weapons.h"

static const Rac4HostApi* api;
static Gain gains[WEAPONS];

static void on_player_tick(void* event_data, void* user_data) {
    int i;

    (void)event_data;
    (void)user_data;
    for (i = 0; i < WEAPONS; ++i) {
        Weapon w;

        if (read_weapon(api, i, &w)) {
            multiply_gain(api, &gains[i], weapon_address(i) + 4, 10, 100000, 99999999);
        } else {
            gains[i].known = 0;
        }
    }
}

static void on_toggle(int on) {
    int i;

    (void)on;
    for (i = 0; i < WEAPONS; ++i) {
        gains[i].known = 0;
    }
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Weapon XP x10", "1.0", NULL, "Rewards", 0, on_toggle};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
