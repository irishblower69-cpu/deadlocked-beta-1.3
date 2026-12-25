#include "common.h"
/* Say whether the value is 11, 12, 13 or 16. */
s32 func_L00_006FF250(s32 value) {
    switch (value) {
    case 11:
    case 12:
    case 13:
    case 16:
        return 1;
    }
    return 0;
}
