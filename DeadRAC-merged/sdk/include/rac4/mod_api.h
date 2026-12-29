/* SPDX-License-Identifier: MIT
 *
 * Code mods for Ratchet: Deadlocked as one .dll each, dropped into the mods folder. Plain C: only
 * numbers, pointers to plain structs and texts cross between the game and a mod, so a mod may be
 * made with any compiler.
 *
 * The game calls a mod's rac4_mod_init once at start, and the mod's hooks on the game's thread, one
 * at a time. A mod that crashes in its own code is turned off and the game goes on. A crash inside
 * the game's code (a game function called with a bad argument) still ends the game.
 *
 * New members and hooks are only added at the end, and RAC4_MOD_ABI_VERSION then goes up by one.
 * Version 2 added loaded_level, group, starts_on and on_toggle; version 3 added a slider (value_name
 * to on_value). Mods of older versions still load.
 *
 * Each mod has a switch in the Mods tab of the menu (the key under Escape). While it is off none of its
 * hooks run. The game remembers the switches.
 */
#ifndef RAC4_MOD_API_H
#define RAC4_MOD_API_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RAC4_MOD_ABI_VERSION 3

#if defined(_WIN32)
#define RAC4_MOD_EXPORT __declspec(dllexport)
#else
#define RAC4_MOD_EXPORT __attribute__((visibility("default")))
#endif

typedef enum Rac4HookId {
    RAC4_HOOK_FRAME_START = 0, /* before the game's next tick (60 a second); event_data: NULL */
    RAC4_HOOK_FRAME_END,       /* after each tick; event_data: NULL */
    RAC4_HOOK_PLAYER_TICK,     /* after each tick Ratchet is in a level; event_data: Rac4PlayerEvent* */
    RAC4_HOOK_LEVEL_LOAD,      /* after the first tick of a level's program; event_data: Rac4LevelEvent* */
    RAC4_HOOK_COUNT
} Rac4HookId;

/* Copies: writing to them changes nothing in the game. Use write_guest for that. */
typedef struct Rac4PlayerEvent {
    int32_t level;
    uint32_t player; /* the PS2 address of the player's block in this level */
    float position[3];
    float health;
} Rac4PlayerEvent;

typedef struct Rac4LevelEvent {
    int32_t level;
    int32_t previous; /* -1: none before it */
} Rac4LevelEvent;

typedef void (*Rac4HookCallback)(void* event_data, void* user_data);

/* What the game gives a mod. Valid until the game ends. */
typedef struct Rac4HostApi {
    uint32_t abi_version;
    /* A line in the game's log. */
    void (*log_info)(const char* mod_name, const char* msg);
    /* Returns 1, or 0 when refused. Only inside rac4_mod_init. */
    int (*register_hook)(Rac4HookId hook, Rac4HookCallback cb, void* user_data);
    /* A function of the game by its name in the decompilation ("func_L01_004E90D0"), to call with
     * its own signature; NULL when there is none. A function named func_LNN_ is for level NN. */
    void* (*get_symbol)(const char* name);

    /* PS2 main memory. The addresses 0x80000000, 0xA0000000 and 0x20000000 up are the same memory
     * as 0. guest_to_host gives NULL, the others 0, when the range is not all inside it. The place
     * of a level's data differs from level to level. */
    void* (*guest_to_host)(uint32_t ps2_addr, size_t access_size);
    int (*read_guest)(uint32_t ps2_addr, void* out_buf, size_t size);
    int (*write_guest)(uint32_t ps2_addr, const void* in_buf, size_t size);

    /* The level whose program is loaded, -1 for none. Since version 2. */
    int (*loaded_level)(void);
} Rac4HostApi;

/* What a mod gives the game. It must stay valid: make it static. */
typedef struct Rac4ModInfo {
    uint32_t abi_version; /* RAC4_MOD_ABI_VERSION */
    const char* name;
    const char* version;
    void (*on_unload)(void); /* called when the game closes; may be NULL */
    /* Since version 2. */
    const char* group;         /* the heading its switch sits under; may be NULL */
    int starts_on;             /* 1: on until the player turns it off; 0: off until turned on */
    void (*on_toggle)(int on); /* the player turned it on (1) or off (0): the place to put back what it
                                * changed. Not called at start, but for a mod with a slider, after
                                * on_value. May be NULL */
    /* Since version 3: a slider under the switch, in percent; on_value NULL for none. The game remembers
     * where it stands (mods/values.txt) and calls on_value at start and at each move, also while the
     * mod is off. */
    const char* value_name;
    int value_min, value_max, value_step, value_start;
    void (*on_value)(int percent);
} Rac4ModInfo;

/* The one function a mod must export: RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* api);
 * NULL refuses to load. */
typedef const Rac4ModInfo* (*Rac4ModInitFn)(const Rac4HostApi* api);

#ifdef __cplusplus
}
#endif
#endif
