/* cflags: -G0 */
#include "common.h"

extern u8 D_002F3408;

u32 func_00498D90(void)
{
  if (D_002F3408 != 0) {
    D_002F3408 = 0;
    return 1;
  }
  return 0;
}
