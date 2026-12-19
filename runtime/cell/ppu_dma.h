#ifndef HOMEBREW_CELL_PPU_DMA_H
#define HOMEBREW_CELL_PPU_DMA_H
#include "../ppu.h"
#include "spu.h"
/* Attach/detach the active PPU memory map. Map ownership remains with its host. */
void spu_attach_ppu(Spu *s, PpuState *ppu);
#endif
