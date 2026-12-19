#include "ppu_lv2.h"
#include "lv2.h"
#include "rofs.h"
#include <stdlib.h>

/* Independent, bounded default-container profile. Guest ELFs can already
 * occupy pieces of the virtual arena. Unrelated mappings are never freed. */
#define HEAP_FIRST UINT32_C(0x10000000)
#define HEAP_END   UINT32_C(0x20000000)
#define HEAP_LIMIT UINT32_C(0x02000000)
#define E_INVALID  UINT32_C(0x80010002)
#define E_NO_MEM   UINT32_C(0x80010004)
#define E_FAULT    UINT32_C(0x8001000d)
#define E_ALIGN    UINT32_C(0x80010010)

static uint32_t available(const PpuState *s) {
    uint32_t left=HEAP_LIMIT;
    for(unsigned i=0;i<s->count;i++)
        if(s->regions[i].lv2_heap) left-=s->regions[i].size;
    return left;
}

static uint32_t allocate(PpuState *s,uint64_t size,uint64_t flags,uint64_t out) {
    uint32_t page;
    if(!size) return E_ALIGN;
    if(flags==0x200) page=65536;
    else if(!flags || flags==0x400) page=1048576;
    else return E_INVALID;
    if(size%page) return E_ALIGN;
    if(size>available(s) || s->count>=PPU_SEG_MAX) return E_NO_MEM;
    /* Validate before mapping: output cannot point into the prospective block. */
    if(!out || !ppu_writable(s,out,4)) return E_FAULT;

    uint64_t at=HEAP_FIRST;
    while(at+size<=HEAP_END) {
        uint64_t next=at;
        for(unsigned i=0;i<s->count;i++) {
            const PpuRegion *r=&s->regions[i];
            uint64_t end=(uint64_t)r->base+r->size;
            if(r->base<at+size && end>at && end>next) next=end;
        }
        if(next!=at) {
            at=(next+page-1)&~(uint64_t)(page-1);
            continue;
        }
        if(ppu_map(s,(uint32_t)at,(uint32_t)size,PPU_R|PPU_W,NULL,0)!=PPU_OK)
            return E_NO_MEM;
        /* Single cooperative PPU: previous ranges remain stable across map. */
        s->regions[s->count-1].lv2_heap=1;
        (void)ppu_write(s,out,4,at);
        return 0;
    }
    return E_NO_MEM;
}

static uint32_t release(PpuState *s,uint64_t addr) {
    for(unsigned i=0;i<s->count;i++) {
        PpuRegion *r=&s->regions[i];
        if(r->lv2_heap && r->base==addr) {
            ppu_invalidate_reservation(s,addr,r->size);
            free(r->bytes);
            *r=s->regions[--s->count];
            return 0;
        }
    }
    return E_INVALID;
}

int ppu_lv2_dispatch(PpuState *s, void *context) {
    uint32_t err;
    switch(s->r[11]) {
        case 801: case 802: case 804: err=cell_fs_call(s,context); break;
        case 348: err=allocate(s,s->r[3],s->r[4],s->r[5]); break;
        case 349: err=release(s,s->r[3]); break;
        case 352: {
            uint64_t info=((uint64_t)HEAP_LIMIT<<32)|available(s);
            /* One bounded write for the two consecutive big-endian u32s. */
            err=s->r[3] && ppu_write(s,s->r[3],8,info)==PPU_OK ? 0 : E_FAULT;
            break;
        }
        default: return cell_lv2_call(s->r[11],s->r)==0 ? PPU_OK : PPU_SYSCALL;
    }
    /* LV2 error_code is signed 32-bit; failure is a guest result, not a trap. */
    s->r[3]=err ? UINT64_C(0xffffffff00000000)|err : 0;
    return PPU_OK;
}
