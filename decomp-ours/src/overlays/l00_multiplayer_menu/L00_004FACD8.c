#include "common.h"

extern void *(*D_00498EA4[])(s32);

/* The menu library's malloc: hands the size to the allocator in its table. */
void *func_L00_004FACD8(s32 size) {
    return D_00498EA4[0](size);
}
