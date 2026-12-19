#include "hb_spu_job.h"
#include "spu_elf.h"
#include <stdlib.h>
#include <string.h>

enum { BLOCK_SIZE=16, IMAGE_MAX=4096, INSTRUCTION_LIMIT=256, JOB_STOP=0x1234, JOB_REPLY=42 };
typedef struct {
    uint32_t address;
    uint8_t bytes[BLOCK_SIZE];
    bool got,put;
} Window;

static const uint8_t *read_span(const PpuState *ppu,uint64_t at,uint64_t n,unsigned flags){
    if(!ppu || ppu->count>PPU_SEG_MAX || !at || at>UINT32_MAX ||
       !n || n>UINT64_C(0x100000000)-at)return NULL;
    for(unsigned i=0;i<ppu->count;i++){
        const PpuRegion *r=&ppu->regions[i];
        if(r->bytes && (r->flags&flags)==flags && at>=r->base && at+n<=(uint64_t)r->base+r->size)
            return r->bytes+(size_t)(at-r->base);
    }
    return NULL;
}

static uint8_t *staged_dma(void *ctx,uint64_t ea,size_t size,bool write){
    Window *w=ctx;
    if(ea!=w->address || size!=sizeof w->bytes || w->put || (write!=w->got))return NULL;
    if(write)w->put=true;else w->got=true;
    return w->bytes;
}

unsigned hb_spu_job(PpuState *ppu,uint64_t image,uint64_t n,uint64_t block){
    if(n>IMAGE_MAX || (block&15))return HB_SPU_JOB_ARGS;
    const uint8_t *src=read_span(ppu,image,n,PPU_R);
    const uint8_t *old=read_span(ppu,block,BLOCK_SIZE,PPU_R|PPU_W);
    if(!src || !old || (image<block+BLOCK_SIZE && block<image+n))return HB_SPU_JOB_ARGS;
    Window w={.address=(uint32_t)block};
    memcpy(w.bytes,old,sizeof w.bytes);
    Spu *spu=calloc(1,sizeof *spu);
    if(!spu)return HB_SPU_JOB_RUN;
    if(spu_load_elf(spu,src,(size_t)n)!=SPU_ELF_OK){free(spu);return HB_SPU_JOB_ELF;}
    spu_attach_dma(spu,staged_dma,&w);
    uint32_t reply=0;
    bool valid=spu_send(spu,w.address) && spu_run(spu,INSTRUCTION_LIMIT)==SPU_STOPPED &&
        spu->stop_code==JOB_STOP && spu_receive(spu,&reply) && reply==JOB_REPLY &&
        w.got && w.put && !spu->in_used;
    free(spu);
    if(!valid)return HB_SPU_JOB_RUN;
    /* No guest memory or reservations change before this single success write. */
    return ppu_store_bytes(ppu,block,w.bytes,sizeof w.bytes)==PPU_OK ? HB_SPU_JOB_OK : HB_SPU_JOB_ARGS;
}
