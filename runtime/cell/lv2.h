#ifndef HOMEBREW_CELL_LV2_H
#define HOMEBREW_CELL_LV2_H
#include <stdint.h>
/* Syscall ID is conventionally in guest r11. Success writes r3; unsupported
 * calls return 1 to the host without altering any guest register. */
int cell_lv2_call(uint64_t syscall_no, uint64_t gpr[32]);
#endif
