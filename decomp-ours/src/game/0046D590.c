/* cflags: @ee29 -O2 -G8 */
#include "common.h"

extern s32 D_00221440;

s32 func_0046D590(s32 param_1)
{
  if (param_1 != 0xff) {
    return D_00221440 <= param_1;
  }
  return 0;
}
