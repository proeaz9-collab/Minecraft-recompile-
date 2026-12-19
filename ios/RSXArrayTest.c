#include "RSXQueue.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { CTRL=0x10000, BASE=0x70000, IO=0x14000, N=1024, X=512, C=680 };
static void w(PpuState *s,unsigned o,uint32_t v){assert(ppu_write(s,BASE+o,4,v)==PPU_OK);}
static void f(PpuState *s,unsigned o,float v){uint32_t b;memcpy(&b,&v,4);w(s,o,b);}
static void put(PpuState *s,unsigned off){assert(ppu_write(s,CTRL,4,IO+off)==PPU_OK);}
static void expect_fail(HBRSXQueue *q,PpuState *s){
    HBQueueFrame frame={.has_clear=true,.argb=123,.scene={.count=42}};
    uint64_t old,j;assert(ppu_read(s,CTRL+4,4,&old)==PPU_OK);
    uint64_t frames=q->array_frames,verts=q->vertices_fetched,reads=q->indices_fetched,idxframes=q->indexed_frames;
    assert(!hb_rsx_queue_drain(q,s,&frame) && frame.argb==123 && frame.scene.count==42 && frame.has_clear);
    assert(ppu_read(s,CTRL+4,4,&j)==PPU_OK && j==old && q->get==old && q->array_frames==frames && q->vertices_fetched==verts && q->indices_fetched==reads && q->indexed_frames==idxframes);
}
static void indexed(unsigned width){
    PpuState s={0};HBRSXQueue q={0};HBQueueFrame output={0};
    assert(ppu_map(&s,CTRL,12,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(&s,BASE,N+64,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(hb_rsx_queue_bind(&q,&s,CTRL,BASE,N,IO));
    const unsigned store=850+(width==4 ? 2 : 0);
    const uint32_t commands[]={0x41740,0x1022,0x41680,0x80000000|(IO+X),
            0x4168c,0x80000000|(IO+C),0x4174c,0x0844,
            0x8181c,IO+store,width==2 ? 0x11 : 0x01,
            0x41808,5,0x41824,0x02000001,0x41808,0};
    for(unsigned i=0;i<sizeof commands/4;i++)w(&s,i*4,commands[i]);
    for(unsigned i=2;i<=4;i++){ f(&s,X+i*16,10.f+i);f(&s,X+i*16+4,17.f-i);w(&s,C+i*8,0x123400ff|(i<<8));}
    const unsigned index[]={10,4,2,4}; /* nonzero first, repeated/out-of-order vertices */
    for(unsigned i=0;i<4;i++)assert(ppu_write(&s,BASE+store+i*width,width,index[i])==PPU_OK);
    put(&s,sizeof commands);
    w(&s,36,IO+store+1);expect_fail(&q,&s);w(&s,36,commands[9]); /* misaligned */
    w(&s,36,IO+N-width*3);expect_fail(&q,&s);w(&s,36,commands[9]); /* final index beyond mapped aperture */
    w(&s,40,0x10);expect_fail(&q,&s);w(&s,40,0x21);expect_fail(&q,&s);w(&s,40,commands[10]);
    assert(ppu_write(&s,BASE+store+width*3,width,width==2 ? 0xffff : 0x10002)==PPU_OK);
    expect_fail(&q,&s); /* U32 high bits not truncated; restart sentinel is not implemented */
    assert(ppu_write(&s,BASE+store+width*3,width,239)==PPU_OK);expect_fail(&q,&s); /* resulting attribute outside IO */
    assert(ppu_write(&s,BASE+store+width*3,width,4)==PPU_OK);
    assert(hb_rsx_queue_drain(&q,&s,&output) && output.scene.count==3);
    assert(output.scene.v[0].x==14.f && output.scene.v[1].x==12.f && output.scene.v[2].x==14.f);
    assert(q.indexed_frames==1 && q.indices_fetched==3 && q.vertices_fetched==3);
    for(unsigned i=0;i<sizeof commands/4;i++)w(&s,sizeof commands+i*4,commands[i]);
    assert(ppu_write(&s,BASE+store+width,width,3)==PPU_OK); /* no attribute changed */
    put(&s,2*sizeof commands);assert(hb_rsx_queue_drain(&q,&s,&output));
    assert(output.scene.v[0].x==13.f && output.scene.v[1].x==12.f && output.scene.v[2].x==14.f);
    assert(q.indexed_frames==2 && q.indices_fetched==6);
    ppu_drop(&s);
}
int main(void){
    PpuState s={0};HBRSXQueue q={0};HBQueueFrame frame={0};
    /* Write two separate arrays (different padding/strides); active range
     * starts at index 2, not zero. Command order differs from generated guest. */
    assert(ppu_map(&s,CTRL,12,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(&s,BASE,N+64,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(hb_rsx_queue_bind(&q,&s,CTRL,BASE,N,IO));
    const uint32_t cmds[]={0x4168c,0x80000000|(IO+C),0x4174c,0x0844,
                           0x41680,0x80000000|(IO+X),0x41740,0x1022,
                           0x41808,5,0x41814,0x02000002,0x41808,0};
    for(unsigned i=0;i<sizeof cmds/4;i++)w(&s,i*4,cmds[i]);
    for(unsigned i=2;i<=4;i++){
        f(&s,X+i*16,4.25f+i);f(&s,X+i*16+4,8.5f+i);
        w(&s,C+i*8,0x341200ff|(i<<8));
    }
    put(&s,sizeof cmds);
    /* Start/count and base are bounded by the registered aperture, not by
     * arbitrary readable PPU memory (an extra 64 bytes are mapped here). */
    w(&s,44,0x02ffffff);expect_fail(&q,&s);w(&s,44,cmds[11]);
    w(&s,20,0x80000000|(IO+N-4*16-4));expect_fail(&q,&s);w(&s,20,cmds[5]);
    w(&s,4,IO+C);expect_fail(&q,&s);w(&s,4,cmds[1]); /* RSX-local location */
    w(&s,12,0x00010844);expect_fail(&q,&s);w(&s,12,cmds[3]); /* frequency */
    w(&s,28,0x0622);expect_fail(&q,&s);w(&s,28,cmds[7]);
    w(&s,X+4*16,0x7fc01234);expect_fail(&q,&s); /* only last position NaN */
    w(&s,X+4*16,0x7f800000);expect_fail(&q,&s);f(&s,X+4*16,8.25f);
    w(&s,C+4*8,0x34120400);expect_fail(&q,&s);w(&s,C+4*8,0x341204ff);
    w(&s,44,0xf0000002);expect_fail(&q,&s);w(&s,44,cmds[11]); /* 241 vertices */
    assert(hb_rsx_queue_drain(&q,&s,&frame) && frame.has_scene && frame.scene.count==3);
    assert(frame.scene.v[0].x==6.25f && frame.scene.v[1].y==11.5f && frame.scene.v[2].argb==0xff341204);
    assert(q.array_frames==1 && q.vertices_fetched==3 && q.drains==1);
    /* The same commands at a second queue position fetch the current bytes. */
    for(unsigned i=0;i<sizeof cmds/4;i++)w(&s,sizeof cmds+i*4,cmds[i]);
    f(&s,X+2*16,43.75f);w(&s,C+2*8,0xaabbccff);
    put(&s,2*sizeof cmds);
    assert(hb_rsx_queue_drain(&q,&s,&frame) && frame.scene.v[0].x==43.75f && frame.scene.v[0].argb==0xffaabbcc);
    assert(q.array_frames==2 && q.vertices_fetched==6);
    ppu_drop(&s);indexed(2);indexed(4);puts("Indexed U16/U32: nonzero start, repeats, order changes, bounds, late rollback passed.");puts("Guest arrays: independent offsets/strides/start, fractional positions, reread, bounded late failures passed.");
}
