#include "RSXQueue.h"
#include <assert.h>
#include <stdio.h>

enum { CTRL=0x20000,BASE=0x30000,IO=0x1c000 };
static const uint32_t packet[]={0x00081d90,0xff112233,0xf0,0x00041808,5,0x0004194c,0xff332211,
                               0x400c1900,0x00090007,0x002f0054,0x00900100,0x00041808,0};
static void wr(PpuState *s,uint64_t a,uint32_t x){assert(ppu_write(s,a,4,x)==PPU_OK);}
static uint32_t rd(PpuState *s,uint64_t a){uint64_t x=0;assert(ppu_read(s,a,4,&x)==PPU_OK);return (uint32_t)x;}
static void emit(PpuState *s,unsigned offset){for(size_t i=0;i<sizeof packet/4;i++)wr(s,BASE+offset+4*i,packet[i]);}
static void reject(HBRSXQueue *q,PpuState *s,uint32_t desired){
    const uint32_t previous=q->get,visible=rd(s,CTRL+4);const uint64_t drains=q->drains,wraps=q->wraps;
    wr(s,CTRL,desired);
    HBQueueFrame frame={.has_scene=true,.has_clear=true,.argb=42,.scene={.count=99}};
    assert(!hb_rsx_queue_drain(q,s,&frame));
    assert(frame.has_scene && frame.has_clear && frame.argb==42 && frame.scene.count==99);
    assert(q->get==previous && q->drains==drains && q->wraps==wraps && rd(s,CTRL+4)==visible);
}
int main(void){
    PpuState s={0};HBRSXQueue q={0};HBQueueFrame f={0};
    assert(ppu_map(&s,CTRL,16,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(&s,BASE,8192,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(&s,0x42000,1024,PPU_R,NULL,0)==PPU_OK);
    wr(&s,CTRL,123);
    assert(!hb_rsx_queue_bind(&q,&s,CTRL+8,BASE,256,IO)); /* truncated controls */
    assert(!hb_rsx_queue_bind(&q,&s,CTRL,BASE+2,256,IO));
    assert(!hb_rsx_queue_bind(&q,&s,CTRL,0x42000,256,IO)); /* read-only producer RAM */
    assert(!hb_rsx_queue_bind(&q,&s,BASE+64,BASE,256,IO)); /* aliases */
    assert(!hb_rsx_queue_bind(&q,&s,CTRL,BASE,256,UINT64_MAX-3));
    assert(!q.bound && rd(&s,CTRL)==123);
    assert(hb_rsx_queue_bind(&q,&s,CTRL,BASE,8192,IO));
    assert(!hb_rsx_queue_bind(&q,&s,CTRL,BASE,8192,IO));
    assert(rd(&s,CTRL)==IO && rd(&s,CTRL+4)==IO && rd(&s,CTRL+8)==UINT32_MAX);
    assert(hb_rsx_queue_drain(&q,&s,&f) && !f.has_clear && !f.has_scene && !q.drains);
    emit(&s,0);wr(&s,CTRL,IO+sizeof packet);
    assert(hb_rsx_queue_drain(&q,&s,&f) && f.has_clear && f.has_scene && f.argb==0xff112233);
    assert(f.scene.count==3 && f.scene.v[2].x==256 && f.scene.v[2].argb==0xff112233);
    assert(q.drains==1 && !q.wraps && rd(&s,CTRL+4)==IO+sizeof packet);
    /* Empty space, then one explicit back jump, NOP + a clear. */
    wr(&s,BASE+sizeof packet,0);wr(&s,BASE+sizeof packet+4,0x20000000|IO);
    wr(&s,BASE,0);                  /* recycle shorter work at ring head */
    wr(&s,BASE+4,0x81d90);wr(&s,BASE+8,0xff123456);wr(&s,BASE+12,0xf0);
    wr(&s,CTRL,IO+16);assert(hb_rsx_queue_drain(&q,&s,&f));
    assert(q.wraps==1 && q.drains==2 && q.get==IO+16 && f.has_clear && !f.has_scene && f.argb==0xff123456);
    reject(&q,&s,IO+1);reject(&q,&s,IO-4);reject(&q,&s,IO+8192);
    wr(&s,CTRL+4,IO+20);reject(&q,&s,IO+24);wr(&s,CTRL+4,q.get); /* GET owned by consumer */
    wr(&s,BASE+16,0x00081d90);reject(&q,&s,IO+24); /* header demands 2 args, only 1 published */
    wr(&s,BASE+16,0x20000000|(IO+4));reject(&q,&s,IO); /* foreign jump */
    wr(&s,BASE+16,0x20000000|IO);wr(&s,BASE,0x20000000|IO);reject(&q,&s,IO+4); /* loop */
    emit(&s,16);wr(&s,BASE+16+sizeof packet,0x00041808);
    wr(&s,BASE+20+sizeof packet,17);reject(&q,&s,IO+24+sizeof packet); /* late invalid method */
    for(unsigned i=0;i<HB_QUEUE_WORD_BUDGET+1;i++)wr(&s,BASE+16+4*i,0);
    reject(&q,&s,IO+16+4*(HB_QUEUE_WORD_BUDGET+1));
    wr(&s,CTRL,IO+16+4*HB_QUEUE_WORD_BUDGET);
    assert(hb_rsx_queue_drain(&q,&s,&f) && !f.has_clear && !f.has_scene && q.drains==3);
    ppu_drop(&s);assert(!hb_rsx_queue_drain(&q,&s,&f)); /* no cached raw memory pointer */
    puts("PUT/GET: explicit wrap, empty queue, bounds, ownership, late rollback and exact word budget passed.");
}
