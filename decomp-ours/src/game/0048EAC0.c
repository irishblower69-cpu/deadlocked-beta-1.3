#include "common.h"

typedef struct {
    u16 kind;
    u8 pad02[0xC - 2];
    s32 value;
    u8 pad10[0x10];
} Entry;

typedef struct {
    u8 pad0000[0x3014];
    s32 limit;
    Entry *entries;
} Tables;

extern void *D_002214D8;

/* The value of record handle when it exists and is of kind 5, else -1; the low 16 bits are its index. */
s32 func_0048EAC0(s32 handle) {
    s32 index = handle & 0xFFFF;
    Entry *entry;

    if (D_002214D8 != 0 && ((Tables *)D_002214D8)->limit >= index) {
        goto found;
    }
    return -1;
found:
    entry = (Entry *)((u32)((Tables *)D_002214D8)->entries + (index << 5));
    if (entry->kind != 5) {
        return -1;
    }
    return entry->value;
}
