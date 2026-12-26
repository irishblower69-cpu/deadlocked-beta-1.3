/* Hold the jump button (Cross) and Ratchet keeps rising; let go and he falls. */
#include "rac4/mod_api.h"

#define VELOCITY_UP 0x138u /* in the player's block: his upward speed, in units a tick */
#define PAD 0x2F00u        /* and the address of his pad, whose held buttons are at +0x1A0 */
#define CROSS 0x40u
#define RISE 0.13f
#define JUMP_TICKS 15 /* a tap is a normal jump */

static const Rac4HostApi* api;
static int held;

static void on_player_tick(void* event_data, void* user_data) {
    const Rac4PlayerEvent* e = event_data;
    uint32_t pad, buttons;
    float up;

    (void)user_data;
    if (!api->read_guest(e->player + PAD, &pad, sizeof pad)
        || !api->read_guest(pad + 0x1A0u, &buttons, sizeof buttons) || !(buttons & CROSS)) {
        held = 0;
        return;
    }
    if (++held < JUMP_TICKS || !api->read_guest(e->player + VELOCITY_UP, &up, sizeof up)) {
        return;
    }
    if (up < RISE) {
        up = RISE;
        api->write_guest(e->player + VELOCITY_UP, &up, sizeof up);
    }
}

static const Rac4ModInfo info = {RAC4_MOD_ABI_VERSION, "Moon jump (hold jump)", "1.0", NULL, "Cheats", 0, NULL};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    api = host;
    api->register_hook(RAC4_HOOK_PLAYER_TICK, on_player_tick, NULL);
    return &info;
}
