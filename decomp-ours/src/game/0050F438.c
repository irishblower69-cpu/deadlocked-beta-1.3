#include "common.h"

typedef struct {
    u8 pad00[0x34];
    f32 f34;
    f32 f38;
    u8 pad3C[4];
    u16 flags;
    u8 pad42[6];
    f32 speed;
    s16 delay;
    s16 timer;
    u8 mode;
    u8 state;
} State;

typedef struct {
    u8 pad00[0x40];
    State *state;
} Owner;

/* Moves *position down by the owner's speed until it is a step past zero, then waits and starts again. */
void func_0050F438(Owner *owner, f32 *position, f32 start, f32 step) {
    State *state;

    if (step <= start && !(owner->state->flags & 0x100)) {
        return;
    }
    state = owner->state;
    switch (state->state) {
    case 0:
        if (state->flags & 0x40) {
            *position = start + 0.005f;
        }
        if (--owner->state->timer <= 0) {
            owner->state->timer = 0;
            owner->state->state = 1;
        }
        break;
    case 1:
        if (step <= -*position) {
            if (state->flags & 0x200) {
                *position -= step;
                owner->state->state = 3;
            } else {
                state->timer = state->delay;
                owner->state->state = 2;
            }
        }
        *position -= owner->state->speed;
        break;
    case 2:
        if (--state->timer <= 0) {
            owner->state->state = 1;
            owner->state->timer = 0;
            *position = start + 0.005f;
        }
        break;
    }
}
