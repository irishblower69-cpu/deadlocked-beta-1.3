#include "common.h"
/* Return the menu's current value of the kind, or 0 for an unknown kind. */
s32 func_L00_006ACA48(u8 *menu, s32 kind) {
    if (kind == 0) {
        return *(s32 *)(menu + 0x2EF0);
    }
    if (kind == 1) {
        return *(s32 *)(menu + 0x23E4);
    }
    if (kind == 2) {
        return *(s32 *)(menu + 0x22F0);
    }
    return 0;
}
