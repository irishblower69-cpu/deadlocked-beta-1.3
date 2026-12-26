/* An example code mod. It changes nothing: it writes each level load, and Ratchet's place and health
 * every ten seconds, in the game's log. Copy it to start a mod of your own, then run
 * "Build code mods.cmd". What a mod can use is in mod_api.h. */
#include <stdio.h>

#include "rac4/mod_api.h"

static const char* const NAME = "Example mod";
static const Rac4HostApi* api;

static void on_level_load(void* event_data, void* user_data) {
    const Rac4LevelEvent* e = event_data;
    char line[64];

    (void)user_data;
    snprintf(line, sizeof line, "level %d loaded", e->level);
    api->log_info(NAME, line);
}

static void on_player_tick(void* event_data, void* user_data) {
    static unsigned ticks;
    const Rac4PlayerEvent* e = event_data;
    char line[128];

    (void)user_data;
    if (ticks++ % 600 != 0) { /* 60 ticks a second */
        return;
    }
    snprintf(line, sizeof line, "Ratchet is at %.1f %.1f %.1f with %.0f health", e->position[0], e->position[1],
             e->position[2], e->health);
    api->log_info(NAME, line);

    /* To change the game, write to its memory, for example full health:
     *     float health = 50.0f;
     *     api->write_guest(e->player + 0x2E20, &health, sizeof health); */
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Example mod (log only)", "1.0", NULL, "For mod makers", 0, NULL};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_LEVEL_LOAD, on_level_load, NULL);
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
