#include "ppu_dma.h"

static uint8_t *resolve(void *context, uint64_t ea, size_t size, bool put) {
    PpuState *ppu = context;
    const unsigned access = put ? PPU_W : PPU_R;
    const uint64_t addr_limit = UINT64_C(0x100000000);
    if (ea >= addr_limit || !size || size > addr_limit - ea ||
        ppu->count > PPU_SEG_MAX)
        return NULL;
    for (unsigned i = 0; i < ppu->count; i++) {
        PpuRegion *r = &ppu->regions[i];
        if (r->bytes && (r->flags & access) && ea >= r->base &&
            ea + size <= (uint64_t)r->base + r->size) {
            /* This adapter is used only for immediate cooperative transfers. */
            if (put) ppu_invalidate_reservation(ppu, ea, size);
            return r->bytes + (size_t)(ea - r->base);
        }
    }
    return NULL;
}

void spu_attach_ppu(Spu *s, PpuState *ppu) {
    spu_attach_dma(s, ppu ? resolve : NULL, ppu);
}
