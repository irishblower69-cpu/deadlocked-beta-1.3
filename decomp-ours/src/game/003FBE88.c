/* cflags: @ee296 -Os -G0 -mno-split-addresses */
#include "common.h"
#include "pal/block_relocation.h"

extern void func_003FBF60(u32 id, s32 *origin, s32 *count, const void **payload);
extern s32 func_003FC740(u32 source, u32 destination, u32 offset, u32 mode,
                                 s32 count, const void *payload);
extern s32 func_003FC018(u32 source, u32 destination, u32 offset, u32 mode,
                                 s32 count, const void *payload);

void func_003FBE88(u32 base, u32 key, u32 mode, u32 entry)
{
    pal_relocate_block(base, key, mode, entry, func_003FBF60,
                       func_003FC740, func_003FC018);
}
