#include "ppu_lv2.h"
#include "lv2.h"

int ppu_lv2_dispatch(PpuState *state, void *context) {
    (void)context;
    return cell_lv2_call(state->r[11], state->r) == 0 ? PPU_OK : PPU_SYSCALL;
}
