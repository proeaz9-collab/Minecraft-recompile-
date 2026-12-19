#include "spu_elf.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Spu guest;
static uint8_t elf[0x140];
static void put16(unsigned off, uint32_t v) {
    elf[off]=(uint8_t)(v>>8); elf[off+1]=(uint8_t)v;
}
static void put32(unsigned off, uint32_t v) {
    put16(off,v>>16); put16(off+2,v);
}
static void seg(unsigned ph, uint32_t off, uint32_t va, uint32_t sz, uint32_t memsz, unsigned flags) {
    put32(ph,1); put32(ph+4,off); put32(ph+8,va); put32(ph+12,va);
    put32(ph+16,sz); put32(ph+20,memsz); put32(ph+24,flags); put32(ph+28,16);
}
static void build(void) {
    memset(elf,0,sizeof elf);
    memcpy(elf,"\x7f" "ELF" "\x01\x02\x01",7);
    put16(16,2); put16(18,23); put32(20,1); put32(24,0x204);
    put32(28,52); put16(40,52); put16(42,32); put16(44,2);
    seg(52,0x100,0x200,0x20,0x20,5);
    seg(84,0x120,0x600,0x10,0x30,6);
    put32(0x100,0xffffffff); /* invalid instruction skipped by nonzero entry */
    put32(0x104,0x01a00e83); /* rdch $3,29 */
    put32(0x108,0x1cffc183); /* ai $3,$3,-1 */
    put32(0x10c,0x21a00e03); /* wrch 28,$3 */
    put32(0x110,0x00001234); /* stop */
    for (unsigned i=0;i<16;i++) elf[0x120+i]=(uint8_t)(10+i);
}
static void valid(void) {
    build();
    spu_reset(&guest);
    guest.ls[0x610]=99;
    guest.reg[15][2]=99;
    assert(spu_load_elf(&guest,elf,sizeof elf)==SPU_ELF_OK);
    assert(guest.pc==0x204 && guest.reg[15][2]==0);
    assert(memcmp(guest.ls+0x600,elf+0x120,16)==0);
    for (unsigned i=0x610;i<0x630;i++) assert(guest.ls[i]==0);
    assert(guest.reg[1][0]==0x3ffd0);
    const uint8_t backchain[4]={0,3,0xff,0xf0};
    assert(memcmp(guest.ls+0x3ffd0,backchain,4)==0);
    assert(guest.ls[0x3ffff]==0);
    assert(spu_run(&guest,10)==SPU_WAIT_INPUT && guest.pc==0x204);
    assert(spu_send(&guest,43));
    assert(spu_run(&guest,4)==SPU_STOPPED && guest.stop_code==0x1234);
    uint32_t out;
    assert(spu_receive(&guest,&out) && out==42);

    /* The source can alias local store and survive the load's reset. */
    memcpy(guest.ls+0x50,elf,sizeof elf);
    assert(spu_load_elf(&guest,guest.ls+0x50,sizeof elf)==SPU_ELF_OK);
    assert(guest.pc==0x204 && !guest.stopped && guest.ls[0x50]==0);
}
static void damaged(void) {
    const struct Case { unsigned off; uint32_t value; SpuElfResult code; } cases[] = {
        {0,0x53434500u,SPU_ELF_BAD_HEADER}, /* different container; rejected without decoding */
        {28,UINT32_MAX,SPU_ELF_BAD_HEADER}, {24,0x205,SPU_ELF_BAD_ENTRY},
        {24,0x600,SPU_ELF_BAD_ENTRY}, {24,0x3fffc,SPU_ELF_BAD_ENTRY},
        {68,0,SPU_ELF_BAD_ENTRY}, {84,2,SPU_ELF_UNSUPPORTED},
        {92,0x200,SPU_ELF_BAD_SEGMENT}, {92,0x3ffd0,SPU_ELF_BAD_SEGMENT},
        {92,0x601,SPU_ELF_BAD_SEGMENT}, {100,0x40,SPU_ELF_BAD_SEGMENT},
        {104,UINT32_MAX,SPU_ELF_BAD_SEGMENT}, {108,0x80000006u,SPU_ELF_UNSUPPORTED},
        {112,12,SPU_ELF_BAD_SEGMENT}
    };
    spu_reset(&guest); guest.pc=0x80; guest.ls[0x204]=0xac;
    for (unsigned i=0;i<sizeof cases/sizeof cases[0];i++) {
        build(); put32(cases[i].off,cases[i].value);
        assert(spu_load_elf(&guest,elf,sizeof elf)==cases[i].code);
        assert(guest.pc==0x80 && guest.ls[0x204]==0xac);
    }
    build(); elf[5]=1; assert(spu_load_elf(&guest,elf,sizeof elf)==SPU_ELF_BAD_HEADER);
    build(); put16(18,21); assert(spu_load_elf(&guest,elf,sizeof elf)==SPU_ELF_UNSUPPORTED);
    build();
    for (unsigned i=0;i<0x130;i++) assert(spu_load_elf(&guest,elf,i)!=SPU_ELF_OK);
}
int main(int argc, char **argv) {
    valid(); damaged();
    if (argc==2) {
        build();
        FILE *f=fopen(argv[1],"wb"); assert(f);
        assert(fwrite(elf,1,sizeof elf,f)==sizeof elf);
        assert(fclose(f)==0);
    }
    puts("spu-elf: executable, truncated/malformed, overlap and SPU ABI stack tests passed");
    return 0;
}
