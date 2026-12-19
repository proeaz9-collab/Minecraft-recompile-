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
static uint64_t display(HBRSXQueue *q,PpuState *s,HBScanout *f,unsigned op,uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e,int rc){
    s->r[11]=op;s->r[3]=a;s->r[4]=b;s->r[5]=c;s->r[6]=d;s->r[7]=e;
    assert(hb_display_call(q,s,f)==rc);return s->r[3];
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
    /* Distinct local and main apertures; no layout guessing or host pointers. */
    HBScanout img={.valid=true,.id=7,.argb={TAG}};
    const uint32_t cfg=0x14000;
    assert(ppu_map(&s,cfg,24,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(display(&q,&s,&img,HB_GCM_CONFIG,READONLY,0,0,0,0,PPU_OK)==BAD && !q.local_mapped);
    assert(display(&q,&s,&img,HB_GCM_CONFIG,cfg+4,0,0,0,0,PPU_OK)==BAD && !q.local_mapped);
    assert(!display(&q,&s,&img,HB_GCM_CONFIG,cfg,0,0,0,0,PPU_OK) && q.local_mapped);
    assert(rd(&s,cfg)==HB_LOCAL_BASE && rd(&s,cfg+4)==IO && rd(&s,cfg+8)==HB_LOCAL_BYTES && rd(&s,cfg+12)==N);
    assert(!call(&q,&s,HB_GCM_TO_OFFSET,HB_LOCAL_BASE+HB_LOCAL_BYTES-1,OUT+4,0,0) && rd(&s,OUT+4)==HB_LOCAL_BYTES-1);
    assert(call(&q,&s,HB_GCM_TO_OFFSET,HB_LOCAL_BASE+HB_LOCAL_BYTES,OUT+4,0,0)==BAD);
    assert(display(&q,&s,&img,HB_GCM_ACTIVE,OUT+8,0,0,0,0,PPU_OK)==BAD);
    assert(!display(&q,&s,&img,HB_GCM_DISPLAY,2,64,128,16,9,PPU_OK));
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,1,128,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,0,32,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,0,64,15,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,0,64,16,10,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,8,0,64,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,HB_LOCAL_BYTES-64,128,16,9,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_DISPLAY,2,UINT64_MAX,UINT64_MAX,16,9,PPU_OK)==BAD);
    assert(q.slots[2].pitch==128 && q.slots[2].offset==64);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx+4,2,0,0,0,PPU_OK)==BAD);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx,6,0,0,0,PPU_OK)==BAD);
    assert(ppu_write(&s,ctrl,4,4100)==PPU_OK);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx,2,0,0,0,PPU_OK)==BAD);
    assert(ppu_write(&s,ctrl,4,4096)==PPU_OK && ppu_write(&s,ctx+8,4,IO+4100)==PPU_OK);
    assert(display(&q,&s,&img,HB_GCM_FLIP,ctx,2,0,0,0,PPU_OK)==BAD);
    assert(img.id==7 && img.argb[0]==TAG && q.flips==0);
    assert(ppu_write(&s,ctx+8,4,IO+4096)==PPU_OK);
    assert(ppu_write(&s,HB_LOCAL_BASE+64+128*8+4*15,4,TAG)==PPU_OK);
    assert(!display(&q,&s,&img,HB_GCM_FLIP,ctx,2,0,0,0,PPU_YIELD));
    assert(img.valid && img.id==2 && img.argb[16*9-1]==TAG && q.flips==1);
    assert(!display(&q,&s,&img,HB_GCM_ACTIVE,OUT+8,0,0,0,0,PPU_OK) && rd(&s,OUT+8)==0x02000000);
    assert(display(&q,&s,&img,HB_GCM_ACTIVE,READONLY,0,0,0,0,PPU_OK)==BAD);
    ppu_drop(&other);ppu_drop(&s);
    puts("GCM bootstrap: context/control layout, aperture endpoints, invalid sizes, alias/collision rollback and independent sessions passed.");
}
