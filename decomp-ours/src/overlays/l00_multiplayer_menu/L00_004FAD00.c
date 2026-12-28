#include "common.h"

extern void *(*D_00498EA8[])(void *, u32, u32);

/* The menu library's realloc: hands its arguments to the allocator in its table. */
void *func_L00_004FAD00(void *buffer, u32 new_size, u32 old_size) {
    return D_00498EA8[0](buffer, new_size, old_size);
}
