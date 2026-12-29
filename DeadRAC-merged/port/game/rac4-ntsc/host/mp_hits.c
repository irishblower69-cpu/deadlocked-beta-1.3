/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The shooter's console decides about direct hits (common/net/hits.c), as in Up Your Arsenal's
 * online mode: the OmniWrench, the Dual Vipers and the Magma Cannon. The Fusion Rifle's own shot says
 * whom it hit, and what explodes stays with the target.
 *
 * Game: func_L00_005E8398 queues a hit from a record and func_L00_005E8490 one in pieces; func_L00_006BC3B8 takes
 * it out of the queue in the player's update, and leaves it alone for a player of another console.
 * func_L00_006BB568 finds whose hit it was and with which weapon. */
#include <string.h>

#include "mp_net.h"
#include "deadrac/net_hits.h"
#include "rac4_game.h"

int func_L00_005E8398__game(int moby, int record);
int func_L00_006BC3B8__game(gaddr hero, int apply);
int func_L00_006BB568__game(gaddr player, gaddr moby, int keep);
float func_L00_006FFD48(int inventory, int weapon, int part, int level);

#define HERO_INVENTORY 0x26E4u
#define HERO_LEVEL 0x2FB0u
#define HERO_NET 0x2F28u

/* The weapons' numbers (0x003DF150), which are also those of what hit a player. */
enum {
    WRENCH = 1,
    VIPERS = 2,
    MAGMA_CANNON = 3
};

/* The game sets these for the three, with every omega mod (func_L01_003F3928, func_L01_00460530):
 * 1 a hit, 0x20 to 0x400 and 0x800000 the mods, 0x800 and 0x8000 what it may break. */
#define FLAGS 0x0081FDE1u
/* Alpha mods and a hit's own spread, over what the weapon's level gives. */
#define MOST_OVER 3.0f
/* The wrench has no level: a hit takes half of a player's health at most. */
#define WRENCH_MOST 50.0f

static int on(void) {
    const struct mp_client* c = rac4_mp_client();

    return c && c->room.in && c->state.repeats && c->state.match.generation;
}

/* A client's number and one, as 0 is nobody. */
static int32_t member(gaddr hero) {
    const gaddr link = GREF(gaddr, hero + HERO_NET);
    const int client = link ? GREF(int32_t, link) : -1;

    return mp_client_member_at(rac4_mp_client(), client) ? client + 1 : 0;
}

static float damage(gaddr hero, int weapon) {
    if (weapon == WRENCH) {
        return WRENCH_MOST;
    }

    const int inventory = GREF(int32_t, hero + HERO_INVENTORY);

    return inventory
               ? MOST_OVER * func_L00_006FFD48(inventory, weapon, 0, GREF(int32_t, hero + HERO_LEVEL))
               : 0;
}

static int attack(gaddr hero, gaddr source) {
    return func_L00_006BB568__game(hero, source, 0);
}

static void send(int32_t to, const uint8_t* claim, size_t size) {
    mp_client_send(rac4_mp_client(), MP_RELIABLE, to - 1, CHANNEL_HIT_CLAIM, claim, size);
}

static void queue(gaddr moby, gaddr record) {
    func_L00_005E8398__game((int)moby, (int)record);
}

const struct deadrac_net_hits_game mp_hits_game = {
    .at =
        {.place = 0xA0,
         .local = 0x266D,
         .attacker = 0x2E78,
         .weapon = 0x2E7C,
         .moby = 0x2EF0,
         .vehicle = 0x2EF4,
         .slot = 0x2F10,
         .vehicle_moby = 0x2B0,
         .driver = 0x2B8,
         .gunner = 0x2BC},
    .weapon =
        {[WRENCH] = {.burst = 24, .rate = 45, .stream = 1, .swing = 1, .reach = 10},
         [VIPERS] = {.burst = 16, .rate = 24},
         [MAGMA_CANNON] = {.burst = 24, .rate = 24, .pellets = 1}},
    .flags = FLAGS,
    .on = on,
    .player = mp_hero,
    .member = member,
    .damage = damage,
    .attack = attack,
    .queue = queue,
    .send = send,
};

/* The two hooks are test_menu.c's, which asks here whether the hit is still the game's to queue. What
 * the caller left for the game's function (guest.h) is kept over the question. */
static int ask(gaddr moby, gaddr source, const int* flags, gaddr push, float strength) {
    const int quad = deadrac_guest_quad_pending, high = deadrac_guest_hi_pending;
    uint64_t args[8], highs[8];

    memcpy(args, deadrac_guest_quad_args, sizeof args);
    memcpy(highs, deadrac_guest_hi_args, sizeof highs);
    deadrac_guest_quad_pending = deadrac_guest_hi_pending = 0;

    const int pass = flags ? deadrac_net_hits_add(moby, source, *flags, push, strength)
                           : deadrac_net_hits_queue(moby, source);

    memcpy(deadrac_guest_quad_args, args, sizeof args);
    memcpy(deadrac_guest_hi_args, highs, sizeof highs);
    deadrac_guest_quad_pending = pass ? quad : 0;
    deadrac_guest_hi_pending = pass ? high : 0;

    return pass;
}

int rac4_mp_hit_queue(gaddr moby, gaddr record) {
    return !on() || ask(moby, record, NULL, 0, 0);
}

int rac4_mp_hit_add(gaddr moby, gaddr source, int flags, float strength) {
    if (!on()) {
        return 1;
    }

    GFRAME(at, 16);

    /* The push is a vector in $t0. */
    GREF(uint64_t, at) = deadrac_guest_quad_pending ? deadrac_guest_quad_args[4] : 0;
    GREF(uint64_t, at + 8u) = deadrac_guest_hi_pending ? deadrac_guest_hi_args[4] : 0;

    return ask(moby, source, &flags, at, strength);
}

int func_L00_006BB568(gaddr hero, gaddr moby, int keep) {
    const int result = func_L00_006BB568__game(hero, moby, keep);

    deadrac_net_hits_credit(hero, moby);

    return result;
}

/* A hit on a player who is dead already leaves the kill to whom it was: the message about it goes
 * out ticks later. */
int func_L00_006BC3B8(gaddr hero, int apply) {
    const int dead = on() && !(GREF(float, hero + HERO_HEALTH) > 0);
    const int32_t attacker = GREF(int32_t, hero + mp_hits_game.at.attacker);
    const int32_t weapon = GREF(int32_t, hero + mp_hits_game.at.weapon);
    const int hit = func_L00_006BC3B8__game(hero, apply);

    if (dead) {
        GREF(int32_t, hero + mp_hits_game.at.attacker) = attacker;
        GREF(int32_t, hero + mp_hits_game.at.weapon) = weapon;
    }

    return hit;
}
