#include "lv2.h"

int cell_lv2_call(uint64_t syscall_no, uint64_t gpr[32]) {
    switch (syscall_no) {
        case 1:   gpr[3] = 1; break;         /* sole virtual process */
        case 18:  gpr[3] = 0; break;         /* no virtual parent */
        case 147: gpr[3] = 79800000u; break; /* ticks per guest second */
        default: return 1;
    }
    return 0;
}
