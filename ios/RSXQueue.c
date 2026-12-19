#include "RSXQueue.h"
#include "RSXClear.h"
#include "RSXArrays.h"

static bool span(const PpuState *s,uint64_t addr,uint64_t size) {
    if(!s || addr>UINT32_MAX || !size || size>UINT64_C(0x100000000)-addr)return false;
    for(unsigned i=0;i<s->count;i++){
        const PpuRegion *r=&s->regions[i];
        if((r->flags&(PPU_R|PPU_W))==(PPU_R|PPU_W) && addr>=r->base &&
           addr+size<=(uint64_t)r->base+r->size)return true;
    }
    return false;
}
static void be(uint8_t *p,uint32_t x){
    p[0]=(uint8_t)(x>>24); p[1]=(uint8_t)(x>>16); p[2]=(uint8_t)(x>>8); p[3]=(uint8_t)x;
}
bool hb_rsx_queue_bind(HBRSXQueue *q,PpuState *s,uint64_t ctrl,uint64_t base,uint64_t size,uint64_t io) {
    if(!q || q->bound || ((ctrl|base|size|io)&3) || size<HB_QUEUE_MIN || size>HB_QUEUE_MAX ||
       io>UINT32_C(0x1ffffffc) || io+size>UINT32_C(0x20000000) ||
       !span(s,ctrl,12) || !span(s,base,size) || (base<ctrl+12 && ctrl<base+size))return false;
    uint8_t regs[12]; be(regs,(uint32_t)io); be(regs+4,(uint32_t)io); be(regs+8,UINT32_MAX);
    if(ppu_store_bytes(s,ctrl,regs,sizeof regs)!=PPU_OK)return false;
    *q=(HBRSXQueue){.bound=true,.ctrl=(uint32_t)ctrl,.base=(uint32_t)base,.size=(uint32_t)size,
                    .io=(uint32_t)io,.get=(uint32_t)io};
    return true;
}
typedef struct {const HBRSXQueue *q; PpuState *s; uint32_t pos,put; unsigned spent;} Reader;
static bool word(Reader *r,uint32_t *v){
    uint64_t data;
    if(r->spent>=HB_QUEUE_WORD_BUDGET || r->pos==r->put ||
       r->pos<r->q->io || r->pos-r->q->io>=r->q->size ||
       ppu_read(r->s,(uint64_t)r->q->base+(r->pos-r->q->io),4,&data)!=PPU_OK)return false;
    r->spent++;r->pos+=4;*v=(uint32_t)data;return true;
}
bool hb_rsx_queue_drain(HBRSXQueue *q,PpuState *s,HBQueueFrame *out){
    uint64_t put,get;
    if(!q || !q->bound || !out || !span(s,q->ctrl,12) || !span(s,q->base,q->size) ||
       ppu_read(s,q->ctrl,4,&put)!=PPU_OK || ppu_read(s,(uint64_t)q->ctrl+4,4,&get)!=PPU_OK ||
       get!=q->get || (put&3) || put<q->io || put-q->io>=q->size)return false;
    Reader r={q,s,q->get,(uint32_t)put,0};
    bool wrapped=false;
    uint8_t wire[HB_RSX_DRAW_MAX+12];size_t used=0;
    while(r.pos!=r.put){
        uint32_t h;
        if(!word(&r,&h))return false;
        if(!h)continue; /* one-word NOP */
        if(h==(UINT32_C(0x20000000)|q->io)){
            if(wrapped || put>=q->get)return false;
            wrapped=true;r.pos=q->io;continue;
        }
        unsigned count=(h>>18)&0x7ff;
        if(!count || (h&~UINT32_C(0x5ffc1ffc)) || (1+count)*4>sizeof wire-used)return false;
        be(wire+used,h);used+=4;
        for(unsigned i=0;i<count;i++){
            uint32_t arg;if(!word(&r,&arg))return false;
            be(wire+used,arg);used+=4;
        }
    }
    HBQueueFrame pending={0};size_t offset=0;bool arrays=false;unsigned index_reads=0;
    if(used>=12 && wire[0]==0 && wire[1]==8 && wire[2]==0x1d && wire[3]==0x90){
        if(!hb_rsx_clear(wire,12,&pending.argb))return false;
        pending.has_clear=true;offset=12;
    }
    if(used>offset){
        /* The existing immediate profile begins with BEGIN. Arrays start by
         * binding attributes or invalidating cache; no heuristic data fallback. */
        const uint8_t *cmd=wire+offset;
        unsigned first=(((unsigned)cmd[2]<<8)|cmd[3])&0x1ffc;
        if(first==0x1808){
            if(!hb_rsx_immediate(cmd,used-offset,&pending.scene))return false;
        }else {
            if(!hb_rsx_arrays(cmd,used-offset,s,q->base,q->io,q->size,&pending.scene,&index_reads))return false;
            arrays=true;
        }
        pending.has_scene=true;
    }
    /* All parsing completed: only now acknowledge GET and publish effects. */
    if(r.spent && ppu_write(s,(uint64_t)q->ctrl+4,4,put)!=PPU_OK)return false;
    *out=pending;
    if(arrays){q->array_frames++;q->vertices_fetched+=pending.scene.count;
        if(index_reads){q->indexed_frames++;q->indices_fetched+=index_reads;}}
    if(r.spent){q->get=(uint32_t)put;q->drains++;if(wrapped)q->wraps++;}
    return true;
}
