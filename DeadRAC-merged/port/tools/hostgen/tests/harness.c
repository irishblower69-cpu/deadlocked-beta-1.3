/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The smallest runtime that runs hostgen's output, for its tests: game
 * memory as port/runtime lays it out (POSIX only), and the guest.h calls.
 * The port itself links port/runtime instead. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "deadrac/guest.h"

#include <sys/mman.h>

uint8_t* deadrac_guest_base;
gaddr deadrac_guest_sp = GUEST_STACK_TOP;

static gaddr strings_next = GUEST_STRINGS;
static gaddr statics_next = GUEST_STATICS;
static uint64_t cache_generation;

static struct {
    uint64_t site;
    uint32_t size;
    gaddr address;
} static_sites[4096];

static size_t static_site_count;

gaddr deadrac_guest_frame(uint32_t size) {
    deadrac_guest_sp = (deadrac_guest_sp - size) & ~0xFu;
    if (deadrac_guest_sp < GUEST_STACK_BOTTOM) {
        fprintf(stderr, "game stack full\n");
        exit(2);
    }
    return deadrac_guest_sp;
}

gaddr deadrac_guest_static(uint32_t size) {
    gaddr at = statics_next;
    statics_next = (at + size + 15) & ~15u;
    return at;
}

uint64_t deadrac_guest_cache_generation(void) {
    return cache_generation;
}

gaddr deadrac_guest_static_site(uint32_t size, uint64_t site, int* fresh) {
    size_t i;
    for (i = 0; i < static_site_count; ++i) {
        if (static_sites[i].site == site) {
            *fresh = 0;
            return static_sites[i].address;
        }
    }
    if (static_site_count == sizeof static_sites / sizeof static_sites[0]) {
        exit(4);
    }
    static_sites[static_site_count].site = site;
    static_sites[static_site_count].size = size;
    static_sites[static_site_count].address = deadrac_guest_static(size);
    *fresh = 1;
    return static_sites[static_site_count++].address;
}

gaddr deadrac_guest_string(const char* s, size_t size) {
    gaddr at = strings_next;
    memcpy(G(at), s, size);
    strings_next = (at + (gaddr)size + 3) & ~3u;
    return at;
}

#define MAX_FUNCTIONS 4096

static struct {
    int overlay;
    gaddr address;
    deadrac_host_fn fn;
} table[MAX_FUNCTIONS];

static size_t table_count;
static int current_overlay = OPENRAC_OVERLAY_EXE;

void deadrac_guest_register(int overlay, const deadrac_fn_entry* entries, size_t count) {
    for (size_t i = 0; i < count && table_count < MAX_FUNCTIONS; i++) {
        table[table_count].overlay = overlay;
        table[table_count].address = entries[i].address;
        table[table_count].fn = entries[i].fn;
        table_count++;
    }
}

void deadrac_guest_set_overlay(int overlay) {
    current_overlay = overlay;
}

int deadrac_guest_overlay(void) {
    return current_overlay;
}

deadrac_host_fn deadrac_guest_function(gaddr address) {
    for (size_t i = 0; i < table_count; i++) {
        if (table[i].address == address && table[i].overlay == current_overlay) {
            return table[i].fn;
        }
    }
    for (size_t i = 0; i < table_count; i++) {
        if (table[i].address == address && table[i].overlay == OPENRAC_OVERLAY_EXE) {
            return table[i].fn;
        }
    }
    fprintf(stderr, "no function at %08x\n", address);
    exit(3);
}

static struct {
    deadrac_host_fn fn;
    deadrac_regs_thunk thunk;
} thunks[MAX_FUNCTIONS];
static size_t thunk_count;

void deadrac_guest_register_thunks(const deadrac_thunk_entry* entries, size_t count) {
    for (size_t i = 0; i < count && thunk_count < MAX_FUNCTIONS; i++) {
        thunks[thunk_count].fn = entries[i].fn;
        thunks[thunk_count].thunk = entries[i].thunk;
        thunk_count++;
    }
}

uint64_t deadrac_guest_call_regs(gaddr address, const uint64_t* ints, const float* floats, float* result,
                                 int float_result) {
    deadrac_host_fn fn = deadrac_guest_function(address);
    *result = 0.0f;
    for (size_t i = 0; i < thunk_count; i++) {
        if (thunks[i].fn == fn) {
            return thunks[i].thunk(ints, floats, result);
        }
    }
    /* No thunk (OPENRAC_REGS_THUNKS off, or the port's own function): by the cast, as guest.cpp. */
    typedef uint64_t U8;
    typedef U8 (*IntFn)(
        U8, U8, U8, U8, U8, U8, U8, U8, float, float, float, float, float, float, float, float
    );
    typedef float (*FloatFn)(
        U8, U8, U8, U8, U8, U8, U8, U8, float, float, float, float, float, float, float, float
    );
    const U8* i = ints;
    const float* f = floats;
    if (float_result) {
        *result = ((FloatFn)fn)(
            i[0],
            i[1],
            i[2],
            i[3],
            i[4],
            i[5],
            i[6],
            i[7],
            f[0],
            f[1],
            f[2],
            f[3],
            f[4],
            f[5],
            f[6],
            f[7]
        );
        return 0;
    }
    return ((IntFn)fn)(
        i[0],
        i[1],
        i[2],
        i[3],
        i[4],
        i[5],
        i[6],
        i[7],
        f[0],
        f[1],
        f[2],
        f[3],
        f[4],
        f[5],
        f[6],
        f[7]
    );
}

const char* deadrac_guest_function_name(gaddr address) {
    (void)address;
    return NULL;
}

void deadrac_guest_missing(const char* name) {
    printf("missing %s\n", name);
}

void deadrac_guest_report_missing(void) {}

/* A site's first call (guest.h): a stub's is a missing function; a zero-filled call prints its
 * site, which the tests read. */
void deadrac_guest_reach_first(deadrac_reach_site* site) {
    if (strcmp(site->kind, "zero-args") == 0) {
        printf("reach %s\n", site->name);
    } else {
        deadrac_guest_missing(site->name);
    }
}

/* What C translated from assembly needs (deadrac/ee.h). */
#include "deadrac/ee.h"
deadrac_vu0_state deadrac_vu0 = {{{0.0f, 0.0f, 0.0f, 1.0f}}, {0}, {0}, 0.0f, 0.0f, 0.0f, 0.0f};

void deadrac_ee_break(const char* function, uint32_t address) {
    printf("break %s %08X\n", function, address);
}

void deadrac_ee_lost(const char* function, uint32_t target) {
    printf("lost %s %08X\n", function, target);
}

void deadrac_ee_dma_register(const char* function, uint32_t at, uint32_t address) {
    printf("dma register %s %08X %08X\n", function, at, address);
}

/* What the tests' C calls to print (host functions; names other than func_
 * get the game_ prefix in the port, port/tools/hostgen/program.py). */
void game_test_print(int v) {
    printf("%d\n", v);
}

void game_test_print_float(float v) {
    printf("%.3f\n", v);
}

void game_test_print_str(gaddr s) {
    printf("%s\n", (const char*)G(s));
}

void deadrac_game_register_functions(void);
int game_test_main(void);

int main(void) {
    void* base =
        mmap(NULL, 0x100000000ull, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (base == MAP_FAILED) {
        return 4;
    }
    deadrac_guest_base = base;
    mprotect(deadrac_guest_base, GUEST_RAM_SIZE, PROT_READ | PROT_WRITE);
    mprotect(deadrac_guest_base + GUEST_PORT, GUEST_PORT_SIZE, PROT_READ | PROT_WRITE);
    mprotect(deadrac_guest_base + GUEST_VU_MEM, GUEST_VU_MEM_SIZE, PROT_READ | PROT_WRITE);
    mprotect(deadrac_guest_base + GUEST_SCRATCHPAD, GUEST_SCRATCHPAD_SIZE, PROT_READ | PROT_WRITE);
    deadrac_game_register_functions();
    return game_test_main();
}
