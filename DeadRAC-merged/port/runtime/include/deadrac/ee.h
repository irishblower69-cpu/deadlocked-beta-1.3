/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * What the C hostgen writes from a function's assembly needs of the port
 * (port/tools/hostgen/asmc.py): the R5900's instructions on game memory
 * (ee_ops.h), the FPU's divide and roots as the EE computes them, the vector
 * unit's registers, and what to do where the program would have trapped.
 *
 * Such a function keeps the EE's registers in locals: integer registers as
 * 64-bit values (with a second half where it uses 128-bit ones), FPU registers
 * as floats. Its stack is the game stack (guest.h): $sp starts at
 * deadrac_guest_sp, and every call it makes sees deadrac_guest_sp at its $sp.
 */
#ifndef OPENRAC_EE_H
#define OPENRAC_EE_H

#include <math.h>

#include "deadrac/guest.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The integer and float types ee_ops.h computes in, by their width and sign. */
typedef uint8_t deadrac_u8;
typedef int8_t deadrac_s8;
typedef uint16_t deadrac_u16;
typedef int16_t deadrac_s16;
typedef uint32_t deadrac_u32;
typedef int32_t deadrac_s32;
typedef uint64_t deadrac_u64;
typedef int64_t deadrac_s64;
typedef float deadrac_f32;

/* How ee_ops.h declares its helpers on the host. */
#define OPENRAC_EE_INLINE static inline
/* Where game address `a` is (a translation can reach memory through its own, asmc.py's shadows). */
#ifndef OPENRAC_EE_PTR
#define OPENRAC_EE_PTR(a) G(a)
#endif

/* div.s: no infinities (guest.h). Returns `a` over `b` saturated as deadrac_fdiv does. */
#define deadrac_ee_fdiv(a, b) deadrac_fdiv((a), (b))

/* sqrt.s: returns the root of the magnitude of `x` (the EE gives no NaN). */
static inline float deadrac_ee_sqrt(float x) {
    return sqrtf(fabsf(x));
}

/* rsqrt.s: returns `a` over the root of |`b`|, saturating like the divide. */
static inline float deadrac_ee_rsqrt(float a, float b) {
    return deadrac_fdiv(a, sqrtf(fabsf(b)));
}

/* cvt.w.s: truncated toward zero, saturated at the ends of the range (no exception). The EE has
 * no NaN: a float with exponent 255 is a large number, so one the host reads as a NaN saturates
 * by its sign like any other value out of range. */
static inline uint32_t deadrac_ee_cvtws(float f) {
    /* A NaN to the host is a number with exponent 255 to the EE: it saturates by its sign. */
    if (f != f) {
        uint32_t bits;

        memcpy(&bits, &f, 4);
        return (bits >> 31) != 0 ? 0x80000000u : 0x7FFFFFFFu;
    }

    /* 2^31 and above saturate high. */
    if (f >= 2147483647.0f) {
        return 0x7FFFFFFFu;
    }

    /* -2^31 and below saturate low. */
    if (f <= -2147483648.0f) {
        return 0x80000000u;
    }

    return (uint32_t)(int32_t)f;
}

#include "deadrac/ee_ops.h"

/* The one vector unit 0 the program has. */
extern OPENRAC_PART_IMPORT deadrac_vu0_state deadrac_vu0;
#define OPENRAC_VU0 (&deadrac_vu0)
/* The host's VU0 is the program's one state, so there is nothing to copy in or out around a call
 * (the console check copies the real registers, asmc_console). */
#define OPENRAC_VU0_IN()
#define OPENRAC_VU0_OUT()

/* The calling thread's floating point as the EE's: rounding toward zero, denormals read and made
 * as zero (ee.cpp). The game's thread sets it before it runs the game; each argument, when not
 * zero, keeps the host's way of that instead (OPENRAC_ROUND_NEAREST, OPENRAC_DENORMALS). */
void deadrac_ee_float_mode(int round_nearest, int keep_denormals);

/* A break or trap instruction the function reached (a divide by zero check, an assertion of
 * the game's): logged once per place, and the function goes on, as the EE's handler returns. */
void deadrac_ee_break(const char* function, uint32_t address);
/* A jump through a register to a place the function's tables do not list: logged, and the
 * function returns. */
void deadrac_ee_lost(const char* function, uint32_t target);
/* COP0's Count register (mfc0 $9): returns the EE's 294.912 MHz cycle counter, from the host's
 * steady clock. The game reads it only to time its own work (Up Your Arsenal's multiplayer maps'
 * 0x0043F4F8). */
uint32_t deadrac_ee_count(void);

#ifdef __cplusplus
}
#endif

#endif /* OPENRAC_EE_H */
