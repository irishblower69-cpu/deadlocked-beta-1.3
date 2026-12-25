/* cflags: @ee296 -O2 -G0 -fno-strict-aliasing */
#include "common.h"

extern u8 D_003CBD50[];
extern u8 D_003CBE40[];
extern u8 D_003CA128[];
extern u8 D_003FFA40[];
extern u8 *func_003F6470(u8 *, u8 *);
extern void func_003F6A40(void *, void **, u8 *, u8 *, s32 *, u8 *, void *);

void func_003F6B90(void *arg0, void *arg1)
{
    void *tables[3] = {D_003CBD50, D_003CBE40, 0};
    u8 key1[8] = {0x14, 0x90, 0x05, 0xDF, 0x74, 0x18, 0xE5, 0x06};
    u8 key2[8] = {0x15, 0x96, 0x14, 0xDF, 0x2D, 0xA5, 0x35, 0x21};
    s32 len = 8;

    func_003F6A40(arg0, tables, func_003F6470(D_003CA128, key1), func_003F6470(D_003CA128, key2), &len, D_003FFA40, arg1);
}
