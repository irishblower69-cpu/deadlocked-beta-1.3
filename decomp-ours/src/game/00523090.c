#include "common.h"

/* Whether an item of this kind needs no further check. */
s32 func_00523090(u8 *arg0, s32 kind) {
    if (kind == 0 || kind == 6 || kind == 7 || kind == 5 || kind == 8 || kind == 0xB || kind == 0x13 || kind == 0x14
        || kind == 0x17 || kind == 0x18 || kind == 0x19 || kind == 0x1C || kind == 0x1D || kind == 0x1E || kind == 0x69
        || kind == 0x6A || kind == 0x6B || kind == 0x6C || kind == 0x20 || kind == 0x6E || kind == 0x6F || kind == 0x24
        || kind == 0x25 || kind == 0x26 || kind == 0x32 || kind == 0x36 || kind == 0x39 || kind == 0x47 || kind == 0x49
        || kind == 0x4A || kind == 0x4C || kind == 0x44 || kind == 0x40 || kind == 0x4E || kind == 0x42 || kind == 0x56
        || kind == 0x57 || kind == 0x65 || kind == 0x5B || kind == 0x5C || kind == 0x5D || kind == 0x5E || kind == 0x5F
        || kind == 0x41 || kind == 0x60 || kind == 0x61) {
        return 1;
    }
    return 0;
}
