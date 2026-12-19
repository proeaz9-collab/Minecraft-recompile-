#include "ppu.h"
#include <assert.h>
#include <stdio.h>

static unsigned long long read(PpuState *s,uint64_t address){
    uint64_t got=0;assert(ppu_read(s,address,4,&got)==PPU_OK);return got;
}
static void emit(uint64_t x){for(unsigned n=8;n;n--)assert(putchar((int)((x>>(8*(n-1)))&255))!=EOF);}
static void anchor(PpuSession *g,unsigned seed){
    uint64_t base=g->cpu.r[13]-0x7000;
    assert(!(base&63) && read(&g->cpu,base)==seed && read(&g->cpu,base+64)==0);
    for(unsigned i=4;i<64;i++){uint64_t byte=9;assert(ppu_read(&g->cpu,base+i,1,&byte)==PPU_OK && !byte);}
    uint64_t dead=9;
    assert(ppu_read(&g->cpu,base-1,1,&dead)==PPU_MEMORY && dead==9);
    assert(ppu_read(&g->cpu,base+68,1,&dead)==PPU_MEMORY && dead==9);
}
int main(void){
    PpuSession a={0},b={0};
    uint64_t ar=0,br=0;unsigned seed=ZERO_ONLY?0:0x1234;
    uint64_t expected=((uint64_t)seed<<48)|((uint64_t)(seed+1)<<16)|7;
    assert(ppu_session_open(&a)==PPU_OK && ppu_session_open(&b)==PPU_OK);
    anchor(&a,seed);anchor(&b,seed);
    assert(ppu_session_step(&a,1,&ar,NULL,NULL)==PPU_BUDGET);
    assert(ppu_session_step(&a,1000,&ar,NULL,NULL)==PPU_OK && ar==expected);
    assert(read(&a.cpu,a.cpu.r[13]-0x7000)==seed+1 && read(&a.cpu,a.cpu.r[13]-0x7000+64)==7);
    anchor(&b,seed); /* A's writes must never mutate B's already-loaded copy */
    assert(ppu_session_step(&b,1000,&br,NULL,NULL)==PPU_OK && br==ar);
    emit(ar);emit(br);
    ppu_session_close(&a);ppu_session_close(&b);
    assert(ppu_session_open(&a)==PPU_OK);anchor(&a,seed);
    ppu_session_close(&a);
    return fflush(stdout)==EOF;
}
