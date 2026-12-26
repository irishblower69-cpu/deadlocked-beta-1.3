/* Every bolt Ratchet picks up counts as ten. */
#include "gains.h"

static const Rac4HostApi* api;
static Gain gain;

static void on_player_tick(void* event_data, void* user_data) {
    (void)event_data;
    (void)user_data;
    multiply_gain(api, &gain, 0x00171B40, 10, 100000, 99999999);
}

static void on_toggle(int on) {
    (void)on;
    gain.known = 0; /* what came in while it was off is not multiplied */
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Bolts x10", "1.0", NULL, "Rewards", 0, on_toggle};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
