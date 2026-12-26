/* Each weapon keeps the most ammo it has held since the level began. */
#include "weapons.h"

static const Rac4HostApi* api;
static int16_t most[WEAPONS];

static void forget(void) {
    int i;

    for (i = 0; i < WEAPONS; ++i) {
        most[i] = 0;
    }
}

static void on_level_load(void* event_data, void* user_data) {
    (void)event_data;
    (void)user_data;
    forget();
}

static void on_player_tick(void* event_data, void* user_data) {
    int i;

    (void)event_data;
    (void)user_data;
    for (i = 0; i < WEAPONS; ++i) {
        Weapon w;

        if (!read_weapon(api, i, &w)) {
            continue;
        }
        if (w.ammo > most[i]) {
            most[i] = w.ammo;
        } else if (w.ammo < most[i]) {
            api->write_guest(weapon_address(i) + 2, &most[i], sizeof most[i]);
        }
    }
}

static void on_toggle(int on) {
    (void)on;
    forget();
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Infinite ammo", "1.0", NULL, "Cheats", 0, on_toggle};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_LEVEL_LOAD, on_level_load, NULL);
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
