/* Keeps Ratchet's health full. A fall out of the level still kills him. */
#include "rac4/mod_api.h"

static const Rac4HostApi* api;

static void on_player_tick(void* event_data, void* user_data) {
    const Rac4PlayerEvent* e = event_data;
    float most;

    (void)user_data;
    /* The most he can have is kept 0x104 after his health. */
    if (api->read_guest(e->player + 0x2F24, &most, sizeof most) && most > e->health && most <= 1000.0f) {
        api->write_guest(e->player + 0x2E20, &most, sizeof most);
    }
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Infinite health", "1.0", NULL, "Cheats", 0, NULL};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
