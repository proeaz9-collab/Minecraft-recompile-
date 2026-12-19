#include "spu.h"
#include "lv2.h"
#include "pad.h"
#include "ppu_lv2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Spu s;
static void emit(uint32_t pc, uint32_t w) {
    uint8_t bytes[4] = {(uint8_t)(w>>24), (uint8_t)(w>>16), (uint8_t)(w>>8), (uint8_t)w};
    assert(spu_load(&s,pc,bytes,sizeof bytes));
}
static uint32_t ri10(uint32_t op, unsigned t, unsigned a, int n) {
    return (op<<21) | (((uint32_t)n & 1023)<<14) | (a<<7) | t;
}
static uint32_t rr(uint32_t op, unsigned t, unsigned a, unsigned b) {
    return op<<21 | b<<14 | a<<7 | t;
}
static void test_mailbox_program(void) {
    /* Real big-endian fixed bytes for: rdch $3,29; ai $3,$3,-1;
       wrch 28,$3; wrch 28,$3; stop 0x1234. */
    const uint8_t code[] = {
        0x01,0xa0,0x0e,0x83, 0x1c,0xff,0xc1,0x83, 0x21,0xa0,0x0e,0x03,
        0x21,0xa0,0x0e,0x03, 0x00,0x00,0x12,0x34};
    uint32_t x = 0;
    spu_reset(&s);
    assert(spu_load(&s,0,code,sizeof code));
    assert(spu_run(&s,50)==SPU_WAIT_INPUT && s.pc==0);
    for(unsigned i=0;i<4;i++) assert(spu_send(&s,43+i));
    assert(!spu_send(&s,99));
    assert(spu_run(&s,50)==SPU_WAIT_OUTPUT && s.pc==12 && s.in_used==3);
    assert(spu_receive(&s,&x) && x==42);
    assert(spu_run(&s,2)==SPU_STOPPED && s.stop_code==0x1234);
    assert(spu_step(&s)==SPU_STOPPED && s.pc==20);
    assert(spu_receive(&s,&x) && x==42);
    assert(!spu_receive(&s,&x));
}
static void test_count_and_fifo(void) {
    spu_reset(&s);
    emit(0,rr(0xf,1,29,0));
    emit(4,rr(0xd,2,29,0));
    emit(8,rr(0x10d,2,28,0));
    emit(12,rr(0xf,1,28,0));
    emit(16,rr(0xf,2,29,0));
    for(unsigned i=0;i<10;i++) {
        assert(spu_send(&s,0x100+i) && spu_send(&s,0x200+i));
        s.pc=0;
        assert(spu_step(&s)==SPU_CONTINUE && s.reg[1][0]==2);
        assert(spu_run(&s,3)==SPU_BUDGET && s.pc==16 && s.reg[1][0]==0);
        assert(s.reg[2][0]==0x100+i && s.reg[2][1]==0);
        uint32_t out;
        assert(spu_receive(&s,&out) && out==0x100+i);
        assert(spu_step(&s)==SPU_CONTINUE && s.reg[2][0]==1);
        s.pc=4; assert(spu_run(&s,2)==SPU_BUDGET);
        assert(spu_receive(&s,&out) && out==0x200+i);
    }
}
static void test_ls(void) {
    const uint8_t data[16]={0xff,0x99,0x66,0x33, 0,0,0,7, 0,0,0,42, 0,0,0,66};
    const uint32_t expected[4]={0xff996633u,7,42,66};
    spu_reset(&s);
    assert(spu_load(&s,SPU_LS_SIZE-16,data,sizeof data));
    assert(!spu_load(&s,SPU_LS_SIZE-8,data,sizeof data));
    assert(!spu_load(&s,UINT32_MAX,data,1));
    assert(spu_load(&s,SPU_LS_SIZE,NULL,0));
    assert(!spu_load(&s,1,NULL,1));
    s.reg[3][0]=15; /* unaligned effective address wraps then aligns */
    emit(0,ri10(0x1a0,3,3,-1)); /* t and a may alias */
    emit(4,ri10(0x120,3,0,16));
    assert(spu_run(&s,2)==SPU_BUDGET);
    assert(!memcmp(s.reg[3],expected,sizeof expected));
    assert(!memcmp(s.ls+256,data,sizeof data));
}
static void test_vector(void) {
    struct V {unsigned op; uint32_t want[4];};
    static const struct V cases[] = {
        {0xc0,{1,5,8,0}}, {0x40,{3,1,0,0}}, {0xc1,{2,2,4,0}},
        {0x41,{UINT32_MAX,3,4,0}}, {0x241,{0xfffffffd,1,0,0}},
        {0x3c0,{0,0,UINT32_MAX,UINT32_MAX}}
    };
    static const uint32_t a[]={UINT32_MAX,2,4,0}, b[]={2,3,4,0};
    for(unsigned i=0;i<sizeof cases/sizeof *cases;i++) {
        spu_reset(&s); memcpy(s.reg[2],a,sizeof a); memcpy(s.reg[3],b,sizeof b);
        emit(0,rr(cases[i].op,3,2,3));
        assert(spu_step(&s)==SPU_CONTINUE);
        assert(!memcmp(s.reg[3],cases[i].want,sizeof b));
    }
}
static void test_control(void) {
    spu_reset(&s);
    emit(0,0x40800101u);  /* il $1,2 */
    emit(4,ri10(0xe0,1,1,-1));
    emit(8,(0x108u<<21)|(0xffffu<<7)|1); /* brnz $1,-4 */
    emit(12,(0x100u<<21)|(2u<<7)|1);    /* brz $1,+8 */
    emit(16,0xffffffffu);
    emit(20,(0x208u<<21)|(0xf123u<<7)|3); /* ilhu $3,0xf123 */
    emit(24,(0x304u<<21)|(0xabcdu<<7)|3); /* iohl $3,0xabcd */
    emit(28,0x40200000u); emit(32,0x00200000u);
    emit(36,0x190u<<21); /* br . */
    assert(spu_run(&s,50)==SPU_BUDGET && s.pc==36 && s.reg[1][0]==0);
    for(unsigned k=0;k<4;k++) assert(s.reg[3][k]==0xf123abcdu);
    emit(s.pc,0xffffffffu); assert(spu_step(&s)==SPU_BAD_OPCODE && s.pc==36);
    emit(s.pc,rr(0xd,0,6,0)); assert(spu_step(&s)==SPU_BAD_CHANNEL && s.pc==36);
    s.pc=4u*65535; emit(s.pc,0x00200000u);
    assert(spu_step(&s)==SPU_CONTINUE && s.pc==0);
    s.pc=2; assert(spu_step(&s)==SPU_BAD_PC);
}
static void test_lv2(void) {
    uint64_t regs[32] = {0}, prev[32];
    PpuState guest = {0}; guest.r[11] = 147;
    assert(ppu_lv2_dispatch(&guest,NULL)==PPU_OK && guest.r[3]==79800000u);
    guest.r[11] = 0;
    assert(ppu_lv2_dispatch(&guest,NULL)==PPU_SYSCALL && guest.r[3]==79800000u);
    assert(!cell_lv2_call(1,regs) && regs[3]==1);
    assert(!cell_lv2_call(18,regs) && regs[3]==0);
    assert(!cell_lv2_call(147,regs) && regs[3]==79800000u);
    memcpy(prev,regs,sizeof regs);
    assert(cell_lv2_call(0xabcdef,regs)==1 && !memcmp(prev,regs,sizeof regs));
}
static void test_pad(void) {
    HbPadPort port = {0};
    HbPadSample sample = {0x18,0x40,0,255,127,128};
    uint8_t dst[HB_PAD_RECORD_BYTES + 1];
    memset(dst,0xa5,sizeof dst);
    assert(hb_cell_pad_poll(&port,&sample,dst,3) == HB_PAD_INVALID && dst[0]==0xa5);
    assert(hb_cell_pad_poll(&port,NULL,dst,sizeof dst) == HB_PAD_NO_DEVICE);
    assert(hb_cell_pad_poll(&port,&sample,dst,sizeof dst) == 0);
    const uint8_t expected[] = {0,0,0,8, 0,0,0,0x74, 0,0x18,0,0x40, 0,0,0,255, 0,127,0,128};
    assert(!memcmp(dst,expected,sizeof expected) && dst[132]==0xa5);
    assert(hb_cell_pad_poll(&port,&sample,dst,sizeof dst)==0 && dst[3]==0);
    sample.left_y=5;
    assert(hb_cell_pad_poll(&port,&sample,dst,sizeof dst)==0 && dst[3]==8 && dst[19]==5);
    assert(hb_cell_pad_poll(&port,NULL,dst,sizeof dst)==HB_PAD_NO_DEVICE);
    assert(hb_cell_pad_poll(&port,&sample,dst,sizeof dst)==0 && dst[3]==8);
}
int main(void) {
    test_mailbox_program(); test_count_and_fifo(); test_ls(); test_vector();
    test_control(); test_lv2(); test_pad();
    puts("cell: 7 SPU/LV2/CellPad test groups passed");
    return 0;
}
