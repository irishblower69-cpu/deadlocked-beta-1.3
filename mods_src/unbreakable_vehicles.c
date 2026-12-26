/* The vehicle Ratchet is in is kept at the most health it can have. */
#include "rac4/mod_api.h"

#define RIDE 0x2EF4u /* in the player's block: the record of what he rides, whose object is at +0x2B0 */

static const Rac4HostApi* api;
static uint32_t word(uint32_t address) {
    uint32_t value = 0;

    api->read_guest(address, &value, sizeof value);
    return value;
}

/* The ride's own health is at +0x2E8 and the most it can have at +0x2EC. The vehicle's health record is
 * only a copy, which the game writes again each tick. */
static void on_player_tick(void* event_data, void* user_data) {
    const Rac4PlayerEvent* e = event_data;
    const uint32_t ride = word(e->player + RIDE);
    float health[2];

    (void)user_data;
    if (ride < 0x00100000u || word(ride + 0x2B0u) < 0x00100000u
        || !api->read_guest(ride + 0x2E8u, health, sizeof health)) {
        return; /* on foot */
    }
    if (health[0] > 0.0f && health[0] < health[1] && health[1] < 100000.0f) {
        api->write_guest(ride + 0x2E8u, &health[1], sizeof health[1]);
    }
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Unbreakable vehicles", "1.0", NULL, "Cheats", 0, NULL};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
