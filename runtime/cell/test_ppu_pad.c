#include "ppu_pad.h"
#include <assert.h>
#include <stdio.h>

static uint32_t call(PpuState *s,HbPadService *p,const HbPadSample *sample,unsigned op,uint64_t a,uint64_t b){
    s->r[11]=op; s->r[3]=a; s->r[4]=b;
    assert(hb_ppu_pad_call(s,p,sample)==PPU_OK);
    assert(s->r[3]==0 || (s->r[3]>>32)==UINT32_MAX);
    return (uint32_t)s->r[3];
}
static uint64_t read_(PpuState *s,uint64_t a,unsigned width){
    uint64_t v; assert(ppu_read(s,a,width,&v)==PPU_OK); return v;
}
int main(void){
    PpuState s={0}; HbPadService a={0},b={0};
    HbPadSample pad={0x20,0x40,128,128,255,19};
    assert(ppu_map(&s,0x2000,256,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(ppu_map(&s,0x3000,256,PPU_R,NULL,0)==PPU_OK);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x2000)==0x80121104);
    assert(call(&s,&a,&pad,HB_IO_PAD_INIT,0,0)==HB_PAD_INVALID);
    assert(call(&s,&a,&pad,HB_IO_PAD_INIT,128,0)==HB_PAD_INVALID);
    assert(call(&s,&a,&pad,HB_IO_PAD_INIT,2,0)==0);
    assert(call(&s,&a,&pad,HB_IO_PAD_INIT,1,0)==0x80121103);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,1,0x2000)==HB_PAD_NO_DEVICE);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,127,0x2000)==HB_PAD_INVALID);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0)==HB_PAD_INVALID);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x3000)==HB_PAD_INVALID);
    assert(ppu_write(&s,0x20fc,4,0xaabbccdd)==PPU_OK);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x20fc)==HB_PAD_INVALID);
    assert(read_(&s,0x20fc,4)==0xaabbccdd && !a.port0.reported);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x2000)==0);
    assert(read_(&s,0x2000,4)==8 && read_(&s,0x2008,4)==0x00200040);
    assert(read_(&s,0x2010,4)==0x00ff0013);
    /* A second read must preserve buttons even in a DIFFERENT, dirty buffer. */
    assert(ppu_write(&s,0x20cc,4,0x11223344)==PPU_OK);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x20c8)==0);
    assert(read_(&s,0x20c8,4)==0 && read_(&s,0x20cc,4)==0x11223344);
    assert(call(&s,&b,&pad,HB_IO_PAD_READ,0,0x2000)==0x80121104);
    assert(call(&s,&a,NULL,HB_IO_PAD_READ,0,0x2000)==HB_PAD_NO_DEVICE);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x2000)==0 && read_(&s,0x2000,4)==8);
    assert(call(&s,&a,&pad,HB_IO_PAD_END,0,0)==0);
    assert(call(&s,&a,&pad,HB_IO_PAD_END,0,0)==0x80121104);
    assert(call(&s,&a,&pad,HB_IO_PAD_INIT,127,0)==0);
    assert(call(&s,&a,&pad,HB_IO_PAD_INFO2,0x20fc,0)==HB_PAD_INVALID && a.assignment_changed);
    assert(read_(&s,0x20fc,4)==0xaabbccdd);
    assert(call(&s,&a,&pad,HB_IO_PAD_INFO2,0x2000,0)==0);
    assert(read_(&s,0x2000,8)==UINT64_C(0x0000000700000001));
    assert(read_(&s,0x200c,4)==3 && !a.assignment_changed);
    assert(call(&s,&a,&pad,HB_IO_PAD_INFO2,0x2000,0)==0 && read_(&s,0x200c,4)==1);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x2000)==0 && read_(&s,0x2000,4)==8);
    /* Unplug and reconnect across unpolled ticks. The same sample must be
     * sent again and the pending assignment edge may not disappear. */
    hb_ppu_pad_snapshot(&a,NULL);
    hb_ppu_pad_snapshot(&a,&pad);
    assert(!a.port0.reported && a.assignment_changed);
    assert(call(&s,&a,&pad,HB_IO_PAD_INFO2,0x2000,0)==0 && read_(&s,0x200c,4)==3);
    assert(call(&s,&a,&pad,HB_IO_PAD_READ,0,0x2000)==0 && read_(&s,0x2000,4)==8);
    ppu_drop(&s); puts("PPU pad: isolated life cycle, unmapped/short ranges, disconnect, changed/held reports passed.");
}
