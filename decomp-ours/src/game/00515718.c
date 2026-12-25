#include "common.h"

s32 func_00515718(s32 param_1) {
  if (*(s32 *)(param_1 + 0x2314) == 2) {
    return *(u32 *)(param_1 + 0x2318);
  }
  return 0xffffffff;
}
