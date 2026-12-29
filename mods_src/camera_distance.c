/* Keeps the camera farther from Ratchet or nearer, by the slider under its switch: 100 is the game's own
 * distance. In solo and in split screen; online the game keeps its own. */
#include "rac4/mod_api.h"

static void (*set_distance)(float times);
static int is_on;
static int percent = 150;

static void apply(void) {
    set_distance(is_on ? (float)percent / 100.0f : 1.0f);
}

static void on_toggle(int on) {
    is_on = on;
    apply();
}

static void on_value(int value) {
    percent = value;
    apply();
}

static const Rac4ModInfo info = {
    RAC4_MOD_ABI_VERSION, "Camera distance", "1.0", NULL, "Camera", 0, on_toggle,
    "Distance", 50, 300, 10, 150, on_value};

RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* host) {
    set_distance = (void (*)(float))host->get_symbol("deadrac_camera_distance");
    return set_distance != NULL ? &info : NULL;
}
