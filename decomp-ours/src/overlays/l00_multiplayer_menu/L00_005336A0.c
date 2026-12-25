/* cflags: @ee296 -Os -G0 -mno-split-addresses */
#include "common.h"
#include "pal/block_relocation.h"

extern void func_L00_00533778(u32 id, s32 *origin, s32 *count, const void **payload);
extern s32 func_L00_00533F58(u32 source, u32 destination, u32 offset, u32 mode,
                                 s32 count, const void *payload);
extern s32 func_L00_00533830(u32 source, u32 destination, u32 offset, u32 mode,
                                 s32 count, const void *payload);

void func_L00_005336A0(u32 base, u32 key, u32 mode, u32 entry)
{
    pal_relocate_block(base, key, mode, entry, func_L00_00533778,
                       func_L00_00533F58, func_L00_00533830);
}
