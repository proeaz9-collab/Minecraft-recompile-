#include "RSXQueue.h"
#include <assert.h>
#include <stdio.h>
enum { IO=0x100000, N=0x100000, OUT=0x12000, READONLY=0x13000 };
#define BAD UINT64_C(0xffffffff80210003)
#define ALIGN UINT64_C(0xffffffff80210004)
#define FAIL UINT64_C(0xffffffff802100ff)
#define TAG UINT32_C(0xb7f3abcd)
static uint32_t rd(PpuState *s,uint64_t a){uint64_t v=0;assert(ppu_read(s,a,4,&v)==PPU_OK);return (uint32_t)v;}
static uint64_t call(HBRSXQueue *q,PpuState *s,unsigned op,uint64_t a,uint64_t b,uint64_t c,uint64_t d){
    s->r[11]=op;s->r[3]=a;s->r[4]=b;s->r[5]=c;s->r[6]=d;
    assert(hb_gcm_call(q,s)==PPU_OK);return s->r[3];
}
static void seed(PpuState *s) {
    assert(ppu_map(s,IO,N,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(s,OUT,16,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(s,READONLY,4,PPU_R,NULL,0)==PPU_OK);
    assert(ppu_write(s,OUT,4,TAG)==PPU_OK);
}
int main(void){
    PpuState s={0},other={0};HBRSXQueue q={0},fresh={0};
    seed(&s);seed(&other);unsigned original=s.count;
    assert(!call(&q,&s,HB_GCM_CONTROL,0,0,0,0));
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO,OUT,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32768,N,IO+4)==ALIGN);
    assert(call(&q,&s,HB_GCM_INIT,OUT+1,32768,N,IO)==ALIGN);
    assert(call(&q,&s,HB_GCM_INIT,OUT,16384,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32769,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32768,N*2,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,READONLY,32768,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,IO+4,32768,N,IO)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT,32768,N,UINT64_C(0x100100000))==BAD);
    assert(!q.bound && s.count==original && rd(&s,OUT)==TAG && rd(&s,IO+4)==0);
    assert(!call(&q,&s,HB_GCM_INIT,OUT,262144,N,IO));
    uint32_t ctx=rd(&s,OUT),ctrl=(uint32_t)call(&q,&s,HB_GCM_CONTROL,0,0,0,0);
    assert(q.gcm && s.count==original+1 && ctx && ctrl && ctx!=ctrl);
    assert(rd(&s,ctx)==IO+4096 && rd(&s,ctx+4)==IO+32768-4 && rd(&s,ctx+8)==IO+4096 && !rd(&s,ctx+12));
    assert(rd(&s,ctrl)==4096 && rd(&s,ctrl+4)==4096 && rd(&s,ctrl+8)==UINT32_MAX);
    assert(q.mem_base==IO && q.mem_size==N && q.io==4096 && q.size==32768-4096);
    assert(!call(&q,&s,HB_GCM_TO_OFFSET,IO,OUT+4,0,0) && rd(&s,OUT+4)==0);
    assert(!call(&q,&s,HB_GCM_TO_OFFSET,IO+N-1,OUT+4,0,0) && rd(&s,OUT+4)==N-1);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO+N,OUT+4,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO-1,OUT+4,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,UINT64_MAX,OUT+4,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO,OUT+5,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,IO,READONLY,0,0)==BAD);
    assert(call(&q,&s,HB_GCM_INIT,OUT+4,32768,N,IO)==FAIL && rd(&s,OUT+4)==N-1);
    assert(!call(&fresh,&other,HB_GCM_CONTROL,0,0,0,0));
    assert(ppu_map(&other,ctx,4,PPU_R,NULL,0)==PPU_OK);
    assert(call(&fresh,&other,HB_GCM_INIT,OUT,32768,N,IO)==FAIL);
    assert(!fresh.bound && other.count==original+1 && rd(&other,OUT)==TAG);
    ppu_drop(&other);ppu_drop(&s);
    puts("GCM bootstrap: context/control layout, aperture endpoints, invalid sizes, alias/collision rollback and independent sessions passed.");
}
