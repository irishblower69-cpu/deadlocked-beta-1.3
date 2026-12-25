#include "common.h"
/* Say whether the object is of class 0x23FA. */
s32 func_0051ADF0(void *unused, u8 *object) {
    if (object == NULL) {
        return 0;
    }
    return *(s16 *)(object + 0xBC) == 0x23FA;
}
