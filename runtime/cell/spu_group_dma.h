#ifndef HB_SPU_GROUP_DMA_H
#define HB_SPU_GROUP_DMA_H
#include "../ppu.h"
#include "spu.h"
#include <string.h>

/* Synchronous group transaction. The interpreter performs each copy before
 * calling the resolver again, so one read scratch area is sufficient. */
enum { GROUP_DMA_COPY_MAX=16384, GROUP_DMA_PUT_MAX=65536,
       GROUP_DMA_TOTAL_MAX=131072, GROUP_DMA_PUT_COUNT=32 };
typedef struct {uint32_t address,size,offset;} GroupDmaPut;
typedef struct {
    PpuState *ppu;
    unsigned count,used,total;
    GroupDmaPut put[GROUP_DMA_PUT_COUNT];
    uint8_t bytes[GROUP_DMA_PUT_MAX];
    uint8_t read[GROUP_DMA_COPY_MAX];
} GroupDma;

static inline const uint8_t *group_dma_span(const PpuState *ppu,uint64_t at,size_t n,bool write){
    if(!ppu || ppu->count>PPU_SEG_MAX || !n || at>UINT32_MAX ||
       n>UINT64_C(0x100000000)-at)return NULL;
    const unsigned needed=write ? PPU_R|PPU_W : PPU_R;
    for(unsigned i=0;i<ppu->count;i++){
        const PpuRegion *r=&ppu->regions[i];
        if(r->bytes && !(r->flags&PPU_X) && (r->flags&needed)==needed &&
           at>=r->base && at+n<=(uint64_t)r->base+r->size)return r->bytes+(size_t)(at-r->base);
    }
    return NULL;
}

static inline uint8_t *group_dma_stage_put(GroupDma *tx,uint32_t at,size_t n){
    uint8_t *dst=tx->bytes+tx->used;
    tx->put[tx->count++]=(GroupDmaPut){at,(uint32_t)n,tx->used};
    tx->used+=(unsigned)n;tx->total+=(unsigned)n;
    return dst;
}

static inline bool group_dma_stage_list(void *ctx,const SpuDmaWrite *writes,size_t count){
    GroupDma *tx=ctx;
    if(count>GROUP_DMA_PUT_COUNT-tx->count)return false;
    size_t total=tx->total,used=tx->used;
    for(size_t i=0;i<count;i++){
        const SpuDmaWrite *w=&writes[i];
        if(w->size>GROUP_DMA_COPY_MAX || w->size>GROUP_DMA_PUT_MAX-used ||
           w->size>GROUP_DMA_TOTAL_MAX-total || !group_dma_span(tx->ppu,w->ea,w->size,true))
            return false;
        used+=w->size;total+=w->size;
    }
    for(size_t i=0;i<count;i++){
        const SpuDmaWrite *w=&writes[i];
        memcpy(group_dma_stage_put(tx,(uint32_t)w->ea,w->size),w->bytes,w->size);
    }
    return true;
}

static inline uint8_t *group_dma_resolve(void *ctx,uint64_t at,size_t n,bool write){
    GroupDma *tx=ctx;
    if(!n || n>GROUP_DMA_COPY_MAX || n>GROUP_DMA_TOTAL_MAX-tx->total)return NULL;
    const uint8_t *orig=group_dma_span(tx->ppu,at,n,write);
    if(!orig)return NULL;
    if(write){
        if(n>GROUP_DMA_PUT_MAX-tx->used || tx->count==GROUP_DMA_PUT_COUNT)return NULL;
        return group_dma_stage_put(tx,(uint32_t)at,n);
    }
    memcpy(tx->read,orig,n);
    const uint64_t end=at+n;
    /* Follow the guest's ordering, even for partially overlapping writes. */
    for(unsigned i=0;i<tx->count;i++){
        const GroupDmaPut *p=&tx->put[i];
        const uint64_t pend=(uint64_t)p->address+p->size;
        const uint64_t left=p->address>at ? p->address : at;
        const uint64_t right=pend<end ? pend : end;
        if(left<right)memcpy(tx->read+(size_t)(left-at),tx->bytes+p->offset+(size_t)(left-p->address),
                             (size_t)(right-left));
    }
    tx->total+=(unsigned)n;
    return tx->read;
}

static inline bool group_dma_commit(GroupDma *tx){
    /* No SPU writes touch live mappings. Validate all destinations once
     * more before the first live write. The sole PPU owner cannot remap
     * concurrently; ordered stores also invalidate reservations normally. */
    for(unsigned i=0;i<tx->count;i++){
        const GroupDmaPut *p=&tx->put[i];
        if(!group_dma_span(tx->ppu,p->address,p->size,true))return false;
    }
    for(unsigned i=0;i<tx->count;i++){
        const GroupDmaPut *p=&tx->put[i];
        (void)ppu_store_bytes(tx->ppu,p->address,tx->bytes+p->offset,p->size);
    }
    return true;
}
#endif
