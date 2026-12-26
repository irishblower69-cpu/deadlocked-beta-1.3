/* One source, a mod per KIND (dll_mods_test.cpp). */
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wunused-const-variable"
#include "rac4/mod_api.h"

static const Rac4HostApi* s_api;

static void count(void* event, void* user) {
    uint32_t n = 0;
    s_api->read_guest((uint32_t)(uintptr_t)user, &n, 4);
    n += 1;
    s_api->write_guest(0x80000000u + (uint32_t)(uintptr_t)user, &n, 4);
    (void)event;
}
static void level(void* event, void* user) {
    s_api->write_guest(0x40, event, sizeof(Rac4LevelEvent));
    (void)user;
}
static void player(void* event, void* user) {
    s_api->write_guest(0x60, event, sizeof(Rac4PlayerEvent));
    ((Rac4PlayerEvent*)event)->health = -1.0f; /* its own copy */
    (void)user;
}
static void crash(void* event, void* user) {
    count(event, user);
    *(volatile int*)(uintptr_t)8 = 1;
}
static void bad_calls(void* event, void* user) {
    char b[8];
    int ok = s_api->guest_to_host(0x02000000u, 1) == 0 && s_api->guest_to_host(0x01FFFFFCu, 8) == 0
             && s_api->guest_to_host(0x70000000u, 4) == 0 && s_api->guest_to_host(0x100, 0) == 0
             && s_api->guest_to_host(0x100, (size_t)-1) == 0 && s_api->guest_to_host(0x01FFFFFCu, 4) != 0
             && s_api->read_guest(0x100, (void*)(uintptr_t)16, 4) == 0
             && s_api->write_guest(0x100, (void*)(uintptr_t)16, 4) == 0
             && s_api->read_guest(0x100, b, 8) == 1 && s_api->get_symbol("nope") == 0
             && s_api->get_symbol((const char*)(uintptr_t)16) == 0 && s_api->get_symbol("known") != 0
             && s_api->register_hook(RAC4_HOOK_FRAME_END, count, 0) == 0;
    s_api->log_info((const char*)(uintptr_t)16, 0);
    s_api->write_guest(0x90, &ok, 4);
    (void)event; (void)user;
}
static void gone(void) { count(0, (void*)(uintptr_t)0xA0); }

static void toggled(int on) {
    const uint32_t v = on ? 1 : 2;
    s_api->write_guest(0xB0, &v, 4);
}

#if KIND == 6
/* Version 1's struct, right before memory that cannot be read, would crash a reader of version 2's. */
typedef struct { uint32_t abi_version; const char* name; const char* version; void (*on_unload)(void); } InfoOne;
static const InfoOne s_one = {1, "one", "1", 0};
#endif
static const Rac4ModInfo s_info = {KIND == 3 ? 99 : RAC4_MOD_ABI_VERSION, KIND == 7 ? "off" : "test", "1", gone, "Group", KIND != 7, toggled};

#if KIND == 4
RAC4_MOD_EXPORT int not_a_mod(void) { return 0; }
#else
RAC4_MOD_EXPORT const Rac4ModInfo* rac4_mod_init(const Rac4HostApi* api) {
    s_api = api;
    api->register_hook(RAC4_HOOK_FRAME_END, KIND == 1 ? crash : count, (void*)(uintptr_t)(0x10 + 4 * KIND));
#if KIND == 0
    api->register_hook(RAC4_HOOK_FRAME_START, count, (void*)(uintptr_t)0x30);
    api->register_hook(RAC4_HOOK_LEVEL_LOAD, level, 0);
    api->register_hook(RAC4_HOOK_LEVEL_LOAD, count, (void*)(uintptr_t)0x34);
    api->register_hook(RAC4_HOOK_PLAYER_TICK, player, 0);
    api->register_hook(RAC4_HOOK_FRAME_END, bad_calls, 0);
    if (api->register_hook((Rac4HookId)99, count, 0) || api->register_hook(RAC4_HOOK_FRAME_END, 0, 0)) return 0;
#elif KIND == 2
    *(volatile int*)(uintptr_t)8 = 1; /* after it registered a hook */
#elif KIND == 5
    return (const Rac4ModInfo*)(uintptr_t)16;
#elif KIND == 6
    return (const Rac4ModInfo*)&s_one;
#elif KIND == 8
    return 0;
#endif
    return &s_info;
}
#endif
