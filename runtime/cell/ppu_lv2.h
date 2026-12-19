#ifndef HOMEBREW_CELL_PPU_LV2_H
#define HOMEBREW_CELL_PPU_LV2_H
#include "../ppu.h"
/* context is NULL or a per-machine CellFs from rofs.h. */
int ppu_lv2_dispatch(PpuState *state, void *context);
#endif
