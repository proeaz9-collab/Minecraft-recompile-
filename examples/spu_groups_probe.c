#include "ppu_lv2.h"
#include "ppu.h"
#include <assert.h>
#include <stdio.h>

enum { OUT=0x1000 };
static uint64_t call(PpuState *s,unsigned op,uint64_t a,uint64_t b,uint64_t c,uint64_t d){
    s->r[11]=op;s->r[3]=a;s->r[4]=b;s->r[5]=c;s->r[6]=d;
    assert(ppu_lv2_dispatch(s,NULL)==PPU_OK);return s->r[3];
}
static uint64_t read4(PpuState *s,uint32_t addr){
    uint64_t v;assert(ppu_read(s,addr,4,&v)==PPU_OK);return v;
}

int main(void){
    PpuState a={0},b={0};
    assert(ppu_map(&a,OUT,16,PPU_R|PPU_W,NULL,0)==PPU_OK && ppu_map(&b,OUT,16,PPU_R|PPU_W,NULL,0)==PPU_OK);
    assert(!call(&a,169,2,0,0,0) && !call(&b,169,1,0,0,0));
    assert(!call(&a,170,OUT,2,120,0));
    uint64_t id=read4(&a,OUT);
    assert(call(&b,180,id,OUT,0,0)==UINT64_C(0xffffffff80010005) && !read4(&b,OUT));
    assert(!call(&b,170,OUT,1,80,0));
    uint64_t second=read4(&b,OUT);
    assert(!call(&a,179,id,99,0,0) && !call(&b,180,second,OUT+4,0,0) && read4(&b,OUT+4)==80);
    assert(!call(&a,171,id,0,0,0) && !call(&b,180,second,OUT+4,0,0) && read4(&b,OUT+4)==80);
    ppu_drop(&a);ppu_drop(&b);
    for(unsigned j=0;j<2;j++){
        PpuSession g={0};uint64_t r=0;
        assert(ppu_session_open(&g)==PPU_OK && !g.cpu.spu_groups.max_threads);
        int code=ppu_session_step(&g,6000,&r,ppu_lv2_dispatch,NULL);
        if(code!=PPU_OK || r!=42)fprintf(stderr,"run %u: status=%d guest result=%llu\n",j,code,(unsigned long long)r);
        assert(code==PPU_OK && r==42);
        assert(g.cpu.spu_groups.max_threads==1 && g.cpu.spu_groups.serial==5);
        for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)assert(!g.cpu.spu_groups.slots[i].id);
        ppu_session_close(&g);
        assert(!g.cpu.spu_groups.serial && !g.cpu.spu_groups.max_threads);
    }
    puts("Original PSL1GHT PPU ELF: public SPU init, group create/reuse/destroy, priority, errors and independent state all verified.");
}
