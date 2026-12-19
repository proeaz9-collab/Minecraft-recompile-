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

/* PSL1GHT sys/spu.h: compact group attribute {nsize, name, type}.
 * Normal groups only; no raw SPU, memory container, threads, or scheduling. */
#define E_AGAIN UINT32_C(0x80010001)
#define E_NO_SUCH UINT32_C(0x80010005)
#define E_BUSY UINT32_C(0x8001000a)

static PpuSpuGroup *spu_group(PpuSpuGroups *book,uint64_t id){
    if(!id || id>UINT32_MAX)return NULL;
    for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)if(book->slots[i].id==(uint32_t)id)return &book->slots[i];
    return NULL;
}

static uint32_t group_attr(PpuState *s,uint64_t ea){
    if(!ea)return 0;
    uint64_t name_and_size,type;
    if((ea&3) || ppu_read(s,ea,8,&name_and_size) || ppu_read(s,ea+8,4,&type))return E_FAULT;
    uint32_t n=(uint32_t)(name_and_size>>32),name=(uint32_t)name_and_size;
    if(type || n>128)return E_INVALID;
    if(n){
        if(!name)return E_FAULT;
        for(unsigned i=0;i<n;i++){
            uint64_t c;
            if(ppu_read(s,(uint64_t)name+i,1,&c))return E_FAULT;
            if(!c)return 0;
        }
        return E_INVALID;
    }
    return 0;
}

static uint32_t spu_groups_call(PpuState *s){
    PpuSpuGroups *book=&s->spu_groups;
    uint64_t op=s->r[11],first=s->r[3],second=s->r[4];
    if(op==169){
        if(!first || first>PPU_SPU_THREADS_MAX || second)return E_INVALID;
        for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)
            if(book->slots[i].id && book->slots[i].threads>first)return E_BUSY;
        book->max_threads=(uint32_t)first;return 0;
    }
    if(op==170){
        uint64_t priority=s->r[5];
        if(!second || second>book->max_threads || priority<16 || priority>255)return E_INVALID;
        if(!first || (first&3) || !ppu_writable(s,first,4))return E_FAULT;
        uint32_t attr_err=group_attr(s,s->r[6]);
        if(attr_err)return attr_err;
        unsigned free_slot=0;
        while(free_slot<PPU_SPU_GROUP_CAP && book->slots[free_slot].id)free_slot++;
        if(free_slot==PPU_SPU_GROUP_CAP || book->serial==0x00ffffffu)return E_AGAIN;
        const uint32_t serial=book->serial+1,id=0x04000000u|serial;
        if(ppu_write(s,first,4,id)!=PPU_OK)return E_FAULT;
        book->serial=serial;
        book->slots[free_slot]=(PpuSpuGroup){id,(uint32_t)second,(uint32_t)priority};
        return 0;
    }
    PpuSpuGroup *g=spu_group(book,first);
    if(!g)return E_NO_SUCH;
    if(op==171){*g=(PpuSpuGroup){0};return 0;}
    if(op==179){
        if(second<16 || second>255)return E_INVALID;
        g->priority=(uint32_t)second;return 0;
    }
    return second && !(second&3) && ppu_write(s,second,4,g->priority)==PPU_OK ? 0 : E_FAULT;
}

int ppu_lv2_dispatch(PpuState *s, void *context) {
    if(!s)return PPU_STATE;
    uint32_t err;
    switch(s->r[11]) {
        case 169: case 170: case 171: case 179: case 180: err=spu_groups_call(s);break;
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
