#include "ppu_dma.h"
#include <string.h>

static uint8_t *span(PpuState *ppu,uint64_t ea,size_t size,unsigned access) {
    const uint64_t addr_limit = UINT64_C(0x100000000);
    if (ea >= addr_limit || !size || size > addr_limit - ea ||
        ppu->count > PPU_SEG_MAX)
        return NULL;
    for (unsigned i = 0; i < ppu->count; i++) {
        PpuRegion *r = &ppu->regions[i];
        if (r->bytes && (r->flags & access) && ea >= r->base &&
            ea + size <= (uint64_t)r->base + r->size) {
            return r->bytes + (size_t)(ea - r->base);
        }
    }
    return NULL;
}

static uint8_t *resolve(void *context, uint64_t ea, size_t size, bool put) {
    PpuState *ppu = context;
    uint8_t *dst = span(ppu,ea,size,put ? PPU_W : PPU_R);
    if (dst && put) ppu_invalidate_reservation(ppu,ea,size);
    return dst;
}

static bool write_list(void *context,const SpuDmaWrite *writes,size_t count) {
    PpuState *ppu = context;
    for (size_t i=0; i<count; i++)
        if (!span(ppu,writes[i].ea,writes[i].size,PPU_W)) return false;
    /* The cooperative owner cannot remap destinations between these passes. */
    for (size_t i=0; i<count; i++) {
        const SpuDmaWrite *w = &writes[i];
        memmove(span(ppu,w->ea,w->size,PPU_W),w->bytes,w->size);
        ppu_invalidate_reservation(ppu,w->ea,w->size);
    }
    return true;
}

void spu_attach_ppu(Spu *s, PpuState *ppu) {
    spu_attach_dma_with_list(s,ppu ? resolve : NULL,ppu ? write_list : NULL,ppu);
}
