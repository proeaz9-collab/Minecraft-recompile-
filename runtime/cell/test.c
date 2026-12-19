#include "spu.h"
#include "lv2.h"
#include "pad.h"
#include "ppu_lv2.h"
#include "ppu_dma.h"
#include "spu_group_dma.h"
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
static uint32_t addr16(unsigned op,unsigned t,int displacement) {
    assert(displacement%4==0);
    return op<<21 | ((uint32_t)(displacement/4)&65535u)<<7 | t;
}
static void test_quad_addressing(void) {
    static const uint8_t data[16]={0xde,0x34,0x56,0x78, 0x01,0x23,0x45,0x67,
        0x10,0x20,0x30,0x40, 0xaa,0xbb,0xcc,0xdd};
    static const uint32_t expected[4]={0xde345678u,0x01234567u,0x10203040u,0xaabbccddu};
    spu_reset(&s);
    assert(spu_load(&s,0x330,data,sizeof data));
    assert(spu_load(&s,0x3fff0,data,sizeof data));
    assert(spu_load(&s,0x20,data,sizeof data));
    memset(s.ls+0x400,0x5d,48);
    s.pc=0x200;
    emit(0x200,addr16(0x184,4,0x33c));
    emit(0x204,addr16(0x104,4,0x41c));
    assert(spu_run(&s,2)==SPU_BUDGET && !memcmp(s.reg[4],expected,sizeof expected));
    assert(!memcmp(s.ls+0x410,data,sizeof data) && s.ls[0x40f]==0x5d && s.ls[0x420]==0x5d);
    s.pc=0x30c;
    emit(s.pc,addr16(0x19c,5,0x30)); /* current PC -> 0x330, following PC would select 0x340 */
    assert(spu_step(&s)==SPU_CONTINUE && !memcmp(s.reg[5],expected,sizeof expected));
    s.pc=0x38c;
    emit(s.pc,addr16(0x11c,5,-0x90)); /* current PC -> 0x2f0, following PC would select 0x300 */
    assert(spu_step(&s)==SPU_CONTINUE && !memcmp(s.ls+0x2f0,data,sizeof data) && s.ls[0x300]==0);
    s.pc=0x80;
    emit(0x80,addr16(0x19c,6,-0x8c)); /* wraps to last quad */
    emit(0x84,addr16(0x184,7,0x3fffc));
    assert(spu_run(&s,2)==SPU_BUDGET && !memcmp(s.reg[6],expected,sizeof expected) &&
           !memcmp(s.reg[7],expected,sizeof expected));
    s.pc=0x90;
    s.reg[2][0]=0xfffffffau; s.reg[3][0]=0x33;
    s.reg[4][0]=0xfffffff8u; s.reg[5][0]=0x58;
    emit(0x90,rr(0x1c4,2,2,3)); /* address wraps, and destination aliases RA */
    emit(0x94,rr(0x144,2,4,5));
    assert(spu_run(&s,2)==SPU_BUDGET && !memcmp(s.reg[2],expected,sizeof expected));
    assert(!memcmp(s.ls+0x50,data,sizeof data) && s.ls[0x4f]==0 && s.ls[0x60]==0);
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
static void test_vector_selection(void) {
    static const uint32_t x[4]={0x11223344u,0x55667788u,0x99aabbccu,0xddeeff00u};
    static const uint32_t y[4]={0xa1b2c3d4u,0xe5f60718u,0x293a4b5cu,0x6d7e8f90u};
    static const uint32_t want[4]={0xa1223344u,0x55f67788u,0x99aa4bccu,0xddeeff90u};
    spu_reset(&s);
    for (unsigned byte=0;byte<16;byte++) {
        s.pc=0;
        emit(0,UINT32_C(0x32800003) | (1u<<(22u-byte)));
        assert(spu_step(&s)==SPU_CONTINUE);
        for (unsigned lane=0;lane<4;lane++) {
            const uint32_t expected=lane==byte/4 ? UINT32_C(0xff000000)>>(8u*(byte%4)) : 0;
            assert(s.reg[3][lane]==expected);
        }
    }
    for (unsigned dst=1;dst<=4;dst++) {
        s.pc=0;
        memcpy(s.reg[1],x,sizeof x); memcpy(s.reg[2],y,sizeof y);
        emit(0,UINT32_C(0x32c21083));  /* fsmbi $3,0x8421 */
        emit(4,UINT32_C(0x80008083) | dst<<21); /* selb $dst,$1,$2,$3 */
        assert(spu_run(&s,2)==SPU_BUDGET && !memcmp(s.reg[dst],want,sizeof want));
    }
    s.pc=0;
    for (unsigned lane=0;lane<4;lane++) {
        s.reg[1][lane]=0xf0f0f0f0u;
        s.reg[2][lane]=0x0f0f0f0fu;
        s.reg[3][lane]=0xaaaaaaaau;
    }
    emit(0,UINT32_C(0x80608083)); /* selb $3,$1,$2,$3, including partial bytes */
    assert(spu_step(&s)==SPU_CONTINUE);
    for (unsigned lane=0;lane<4;lane++) assert(s.reg[3][lane]==0x5a5a5a5au);
}
static void test_shuffle_bytes(void) {
    static const uint32_t x[4]={0x01020304u,0x05060708u,0x090a0b0cu,0x0d0e0f10u};
    static const uint32_t y[4]={0x11121314u,0x15161718u,0x191a1b1cu,0x1d1e1f20u};
    spu_reset(&s);
    for (unsigned dst=1;dst<=4;dst++) {
        emit(0,UINT32_C(0xb0008083) | dst<<21); /* shufb $dst,$1,$2,$3 */
        for (unsigned start=0;start<256;start++) {
            uint32_t select[4]={0,0,0,0}, want[4]={0,0,0,0};
            memcpy(s.reg[1],x,sizeof x);
            memcpy(s.reg[2],y,sizeof y);
            for (unsigned j=0;j<16;j++) {
                const unsigned code=(start+17*j)%256;
                const uint32_t expected=code<128 ? 1+code%32 :
                    code<192 ? 0 : code<224 ? 255 : 128;
                select[j/4]=(select[j/4]<<8)|code;
                want[j/4]=(want[j/4]<<8)|expected;
            }
            memcpy(s.reg[3],select,sizeof select);
            s.pc=0;
            assert(spu_step(&s)==SPU_CONTINUE && s.pc==4);
            assert(!memcmp(s.reg[dst],want,sizeof want));
        }
    }
}
static void test_insertion_controls(void) {
    static const unsigned widths[]={1,2,4,8}, sources[]={3,2,0,0};
    static const uint32_t bases[]={0,0xfedcba9fu,UINT32_MAX};
    spu_reset(&s);
    for (unsigned form=0;form<2;form++)
    for (unsigned size=0;size<4;size++)
    for (unsigned base=0;base<sizeof bases/sizeof *bases;base++)
    for (unsigned dst=2;dst<=4;dst++)
    for (unsigned operand=0;operand<128;operand++) {
        uint8_t bytes[16];
        s.reg[2][0]=bases[base]; s.reg[2][1]=0x11223344u;
        s.reg[3][0]=UINT32_C(0x80000000)+operand; s.reg[3][1]=0xdeadbeefu;
        const uint32_t offset=form && operand>=64 ? (uint32_t)((int)operand-128) : operand;
        const unsigned width=widths[size];
        const unsigned slot=((bases[base]+offset)%16/width)*width;
        for (unsigned i=0;i<16;i++) bytes[i]=(uint8_t)(0x10+i);
        for (unsigned i=0;i<width;i++) bytes[slot+i]=(uint8_t)(sources[size]+i);
        s.pc=0;
        emit(0,rr((form ? 0x1f4 : 0x1d4)+size,dst,2,form ? operand : 3));
        assert(spu_step(&s)==SPU_CONTINUE && s.pc==4);
        for (unsigned k=0;k<4;k++)
            assert(s.reg[dst][k]==((uint32_t)bytes[k*4]<<24 | (uint32_t)bytes[k*4+1]<<16 |
                                   (uint32_t)bytes[k*4+2]<<8 | bytes[k*4+3]));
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
static void test_subroutine_edges(void) {
    static const uint32_t wrapped[4]={0,0,0,0}, absolute[4]={0x84,0,0,0},
        indirect[4]={0x24,0,0,0};
    spu_reset(&s);
    memset(s.reg[5],0xff,sizeof s.reg[5]);
    s.pc=SPU_LS_SIZE-4;emit(s.pc,0x33000105u); /* brsl $5,+8 */
    assert(spu_step(&s)==SPU_CONTINUE && s.pc==4 && !memcmp(s.reg[5],wrapped,sizeof wrapped));
    emit(4,0x337fff85u); /* brsl $5,-4 */
    assert(spu_step(&s)==SPU_CONTINUE && !s.pc && s.reg[5][0]==8);
    memset(s.reg[5],0xff,sizeof s.reg[5]);
    s.pc=0x80;emit(s.pc,0x317fff85u); /* brasl $5,0x3fffc */
    assert(spu_step(&s)==SPU_CONTINUE && s.pc==SPU_LS_SIZE-4 &&
           !memcmp(s.reg[5],absolute,sizeof absolute));
    memset(s.reg[5],0xff,sizeof s.reg[5]);
    s.reg[5][0]=0xa0040093u; s.pc=0x20;emit(s.pc,0x35200285u); /* bisl $5,$5 */
    assert(spu_step(&s)==SPU_CONTINUE && s.pc==0x90 && !memcmp(s.reg[5],indirect,sizeof indirect));
    emit(s.pc,0x35000280u); /* bi $5 */
    assert(spu_step(&s)==SPU_CONTINUE && s.pc==0x24 && !memcmp(s.reg[5],indirect,sizeof indirect));
    for(unsigned control=1;control<4;control++){
        emit(s.pc,0x35200285u | control<<18);
        assert(spu_step(&s)==SPU_BAD_OPCODE && s.pc==0x24 &&
               !memcmp(s.reg[5],indirect,sizeof indirect));
        emit(s.pc,0x35000280u | control<<18);
        assert(spu_step(&s)==SPU_BAD_OPCODE && s.pc==0x24 &&
               !memcmp(s.reg[5],indirect,sizeof indirect));
    }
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
static SpuResult channel_op(unsigned op, unsigned ch, uint32_t value) {
    s.pc = 0x100;
    s.reg[1][0] = value;
    emit(0x100, rr(op, 1, ch, 0));
    return spu_step(&s);
}
static SpuResult write_ch(unsigned ch, uint32_t value) {
    return channel_op(0x10d, ch, value);
}
static SpuResult dma(unsigned cmd, uint32_t lsa, uint64_t ea, unsigned len, unsigned tag) {
    assert(write_ch(16,lsa)==SPU_CONTINUE);
    assert(write_ch(17,(uint32_t)(ea>>32))==SPU_CONTINUE);
    assert(write_ch(18,(uint32_t)ea)==SPU_CONTINUE);
    assert(write_ch(19,len)==SPU_CONTINUE);
    assert(write_ch(20,tag)==SPU_CONTINUE);
    return write_ch(21,cmd);
}
static void test_dma_round_trip(void) {
    uint8_t data[64];
    for (unsigned i=0;i<sizeof data;i++) data[i]=(uint8_t)(7+3*i);
    PpuState ppu = {0};
    assert(ppu_map(&ppu,0x1000,sizeof data,PPU_R,data,sizeof data)==PPU_OK);
    assert(ppu_map(&ppu,0x2000,sizeof data,PPU_R|PPU_W,NULL,0)==PPU_OK);
    spu_reset(&s);
    spu_attach_ppu(&s,&ppu);
    uint32_t a=SPU_LS_SIZE-64;
    assert(dma(0x40,a,0x1000,64,31)==SPU_CONTINUE);
    assert(memcmp(s.ls+a,data,64)==0);
    assert(dma(0x20,a,0x2000,64,0)==SPU_CONTINUE);
    assert(memcmp(ppu.regions[1].bytes,data,64)==0);
    /* Sub-quadword transfers keep their offset within a 16-byte block. */
    assert(dma(0x40,0x208,0x1008,8,2)==SPU_CONTINUE);
    assert(memcmp(s.ls+0x208,data+8,8)==0);
    assert(dma(0x40,0x204,0x1004,4,3)==SPU_CONTINUE);
    assert(dma(0x40,0x202,0x1002,2,4)==SPU_CONTINUE);
    assert(dma(0x40,0x201,0x1001,1,5)==SPU_CONTINUE);
    assert(memcmp(s.ls+0x201,data+1,15)==0);
    assert(dma(0x20,0x208,0x2018,8,2)==SPU_CONTINUE);
    assert(memcmp(ppu.regions[1].bytes+24,data+8,8)==0);
    ppu_drop(&ppu);
    assert(dma(0x40,a,0x1000,64,0)==SPU_BAD_DMA); /* unmapped */
    spu_attach_ppu(&s,NULL);
    assert(dma(0x40,a,0x1000,64,0)==SPU_BAD_DMA);
}
static void test_dma_ordered_commands(void) {
    static const unsigned get_cmd[]={0x41,0x42}, put_cmd[]={0x22,0x21},
        ordering[]={0xc0,0xc8,0xcc};
    const uint32_t mask=0x80000002u;
    uint8_t data[32];
    for (unsigned i=0;i<32;i++) data[i]=(uint8_t)(3+5*i);
    PpuState ppu={0};
    assert(ppu_map(&ppu,0x1000,32,PPU_R,data,32)==PPU_OK);
    assert(ppu_map(&ppu,0x2000,32,PPU_R|PPU_W,NULL,0)==PPU_OK);
    spu_reset(&s);
    spu_attach_ppu(&s,&ppu);
    assert(write_ch(22,mask)==SPU_CONTINUE && write_ch(23,2)==SPU_CONTINUE);
    for (unsigned i=0;i<2;i++) {
        const uint64_t from=0x1000+16*i, into=0x2000+16*i;
        uint8_t expected[16];
        memcpy(expected,data+16*i,sizeof expected);
        assert(dma(get_cmd[i],0x400,from,16,1)==SPU_CONTINUE);
        assert(!memcmp(s.ls+0x400,expected,sizeof expected));
        s.ls[0x407]^=0x7c; expected[7]^=0x7c;
        uint64_t reserve=0;
        assert(ppu_load_reserve(&ppu,(uint32_t)into,4,&reserve)==PPU_OK);
        for (unsigned j=0;j<sizeof ordering/sizeof *ordering;j++) {
            assert(dma(ordering[j],UINT32_MAX,UINT64_MAX,UINT32_MAX,31)==SPU_CONTINUE);
            assert(ppu.reservation_width==4);
            assert(dma(ordering[j],0,0,0,32)==SPU_BAD_DMA && s.pc==0x100);
            assert(s.mfc.tag_ready && s.mfc.tag_status==mask);
        }
        assert(dma(put_cmd[i],0x400,into,16,1)==SPU_CONTINUE);
        assert(ppu.reservation_width==0);
        assert(!memcmp(ppu.regions[1].bytes+16*i,expected,sizeof expected));
        assert(dma(get_cmd[i],0x400,from+1,16,1)==SPU_BAD_DMA);
        assert(dma(put_cmd[i],0x400,from,16,1)==SPU_BAD_DMA);
        assert(!memcmp(ppu.regions[0].bytes,data,sizeof data));
    }
    assert(dma(0x43,0x400,0x1000,16,1)==SPU_UNSUPPORTED_DMA && s.pc==0x100);
    assert(dma(0x10041,0x400,0x1000,16,1)==SPU_UNSUPPORTED_DMA && s.pc==0x100);
    assert(channel_op(0xd,24,0)==SPU_CONTINUE && s.reg[1][0]==mask);
    assert(channel_op(0xd,24,0)==SPU_WAIT_TAG);
    ppu_drop(&ppu);
}
static void test_dma_invalidates_ppu_reservation(void) {
    PpuState ppu={0};
    uint64_t value;
    assert(ppu_map(&ppu,0x2000,256,PPU_R|PPU_W,NULL,0)==PPU_OK);
    spu_reset(&s);
    spu_attach_ppu(&s,&ppu);
    assert(ppu_load_reserve(&ppu,0x2000,4,&value)==PPU_OK);
    assert(dma(0x40,0,0x2000,16,1)==SPU_CONTINUE); /* GET is not a write */
    assert(ppu.reservation_width==4);
    assert(dma(0x20,0,0x20f0,16,1)==SPU_CONTINUE); /* other line */
    assert(ppu.reservation_width==4);
    assert(dma(0x20,0,0x2000,16,1)==SPU_CONTINUE);
    assert(ppu.reservation_width==0);
    assert(ppu_store_conditional(&ppu,0x2000,4,42)==PPU_OK);
    assert((ppu.cr>>28)==0 && ppu_read(&ppu,0x2000,4,&value)==PPU_OK && value==0);
    ppu_drop(&ppu);
}
static void test_dma_rejects(void) {
    PpuState ppu = {0};
    uint8_t fill[32];
    memset(fill,0x9a,sizeof fill);
    assert(ppu_map(&ppu,0x2000,32,PPU_R,fill,sizeof fill)==PPU_OK);
    assert(ppu_map(&ppu,0x2020,32,PPU_W,fill,sizeof fill)==PPU_OK);
    assert(ppu_map(&ppu,0xffffffe0,32,PPU_R|PPU_W,fill,sizeof fill)==PPU_OK);
    spu_reset(&s);
    spu_attach_ppu(&s,&ppu);
    memset(s.ls+0x400, 0x66, 64);
    assert(dma(0x40,0x400,0x2000,0,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,0x2000,3,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,0x2000,16385,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,0x2000,16,32)==SPU_BAD_DMA);
    assert(dma(0x40,0x408,0x2000,8,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x403,0x2003,4,0)==SPU_BAD_DMA);
    assert(dma(0x40,SPU_LS_SIZE-16,0x2000,32,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,0x2000,48,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,0x2020,16,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,UINT64_C(0xfffffff0),32,0)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,UINT64_C(0x100002000),32,0)==SPU_BAD_DMA);
    assert(dma(0x20,0x400,0x2000,16,0)==SPU_BAD_DMA);
    assert(dma(0x20,0x400,0x2020,48,0)==SPU_BAD_DMA);
    assert(dma(0x27,0x400,0x2000,16,0)==SPU_UNSUPPORTED_DMA); /* Reserved list opcode. */
    assert(s.pc==0x100 && !s.mfc.tag_ready);
    for (unsigned i=0;i<64;i++) assert(s.ls[0x400+i]==0x66);
    for (unsigned i=0;i<3;i++) assert(memcmp(ppu.regions[i].bytes,fill,32)==0);
    assert(dma(0x40,0x400,UINT64_C(0xffffffe0),32,0)==SPU_CONTINUE);
    assert(memcmp(s.ls+0x400,fill,32)==0);
    ppu_drop(&ppu);
}

static uint8_t bank[16384];
static uint8_t *resolve_high(void *context, uint64_t ea, size_t size, bool put) {
    const uint64_t base = UINT64_C(0x1a12340000);
    assert(context == bank);
    (void)put;
    if (ea < base || ea - base > sizeof bank || size > sizeof bank - (ea - base))
        return NULL;
    return (uint8_t *)context + (size_t)(ea-base);
}
static void test_dma_high(void) {
    const uint64_t base = UINT64_C(0x1a12340000);
    spu_reset(&s);
    spu_attach_dma(&s,resolve_high,bank);
    for (unsigned i=0;i<sizeof bank;i++) bank[i]=(uint8_t)i;
    assert(dma(0x40,0x400,base,16384,7)==SPU_CONTINUE);
    assert(memcmp(s.ls+0x400,bank,sizeof bank)==0);
    s.ls[0x400+4103]=0xef;
    assert(dma(0x20,0x400,base,16384,7)==SPU_CONTINUE);
    assert(bank[4103]==0xef);
    assert(dma(0x40,0x400,(uint32_t)base,16,7)==SPU_BAD_DMA);
    assert(dma(0x40,0x400,UINT64_MAX-15,32,7)==SPU_BAD_DMA);
}
typedef struct { uint8_t bytes[64], scratch[32]; unsigned reads; } ListReadBank;
static uint8_t *resolve_list_read(void *ctx,uint64_t ea,size_t len,bool put) {
    ListReadBank *bank=ctx;
    const uint64_t base=UINT64_C(0x2a00000000);
    assert(!put);
    bank->reads++;
    if(ea<base || ea-base>=sizeof bank->bytes || len>sizeof bank->bytes-(size_t)(ea-base) ||
       len>sizeof bank->scratch)return NULL;
    memcpy(bank->scratch,bank->bytes+(size_t)(ea-base),len);
    return bank->scratch;
}
static void list_read_item(uint32_t address,uint32_t ctl,uint32_t ea) {
    const uint32_t words[]={ctl,ea};
    uint8_t bytes[8];
    for(unsigned i=0;i<8;i++)bytes[i]=(uint8_t)(words[i/4]>>(8*(3-i%4)));
    assert(spu_load(&s,address,bytes,sizeof bytes));
}
static void test_dma_read_list(void) {
    const uint64_t list_ea=UINT64_C(0x2a00000180);
    ListReadBank bank={0};
    uint8_t want[80], unchanged[80];
    spu_reset(&s);
    spu_attach_dma(&s,resolve_list_read,&bank);
    for(unsigned i=0;i<64;i++)bank.bytes[i]=(uint8_t)(3+3*i);
    list_read_item(0x180,16,0x30);
    list_read_item(0x188,4,0x04);
    list_read_item(0x190,32,0x10);
    memset(want,0x7e,sizeof want);
    memcpy(want,bank.bytes+0x30,16);
    memcpy(want+0x14,bank.bytes+4,4);
    memcpy(want+0x20,bank.bytes+0x10,32);
    for(unsigned op=0x44;op<=0x46;op++) {
        memset(s.ls+0x400,0x7e,sizeof want);
        assert(dma(op,0x400,list_ea,24,4)==SPU_CONTINUE);
        assert(!memcmp(s.ls+0x400,want,sizeof want));
    }
    assert(bank.reads==9 && !s.mfc.tag_ready);
    memset(s.ls+0x400,0x2d,sizeof want); memcpy(unchanged,s.ls+0x400,sizeof unchanged);
    assert(dma(0x44,0x401,list_ea,24,4)==SPU_BAD_DMA);
    assert(dma(0x44,0x400,list_ea+4,24,4)==SPU_BAD_DMA);
    assert(dma(0x44,0x400,list_ea,23,4)==SPU_BAD_DMA);
    assert(dma(0x44,0x400,list_ea,0,4)==SPU_BAD_DMA);
    assert(dma(0x44,0x400,list_ea,16392,4)==SPU_BAD_DMA);
    assert(dma(0x44,0x400,list_ea,24,32)==SPU_BAD_DMA);
    assert(dma(0x44,0x400,UINT64_C(0x2a0003fff0),24,4)==SPU_BAD_DMA);
    assert(dma(0x44,SPU_LS_SIZE-32,list_ea,24,4)==SPU_BAD_DMA);
    assert(dma(0x44,0x180,list_ea,24,4)==SPU_BAD_DMA); /* overlaps its list */
    list_read_item(0x180,0x80000010u,0x30);
    assert(dma(0x44,0x400,list_ea,24,4)==SPU_UNSUPPORTED_DMA);
    list_read_item(0x180,16,0x30);
    list_read_item(0x190,0x00008020u,0x10);
    assert(dma(0x44,0x400,list_ea,24,4)==SPU_BAD_DMA);
    list_read_item(0x190,32,0x12);
    assert(dma(0x44,0x400,list_ea,24,4)==SPU_BAD_DMA);
    list_read_item(0x190,3,0x10);
    assert(dma(0x44,0x400,list_ea,24,4)==SPU_BAD_DMA);
    list_read_item(0x190,32,0xfffffff0u);
    assert(dma(0x44,0x400,UINT64_C(0xffffffff00000180),24,4)==SPU_BAD_DMA);
    assert(bank.reads==9 && !memcmp(s.ls+0x400,unchanged,sizeof unchanged));
    list_read_item(0x190,32,0x1000);
    assert(dma(0x44,0x400,list_ea,24,4)==SPU_BAD_DMA);
    assert(s.pc==0x100 && bank.reads==12 && !s.mfc.tag_ready);
    assert(!memcmp(s.ls+0x400,unchanged,sizeof unchanged));
}
static void test_dma_pause_read_list(void) {
    const uint64_t list_ea=UINT64_C(0x2a00000180);
    ListReadBank bank={0};
    spu_reset(&s);
    spu_attach_dma(&s,resolve_list_read,&bank);
    spu_enable_cooperative_list_resume(&s,false);
    for(unsigned i=0;i<64;i++)bank.bytes[i]=(uint8_t)(13+3*i);
    memset(s.ls+0x400,0x7e,64);
    list_read_item(0x180,0x80000010u,0x30);
    list_read_item(0x188,0x40000004u,0x04); /* invalid until the guest edits it */
    list_read_item(0x190,0x40000020u,0x10);
    assert(write_ch(1,3)==SPU_CONTINUE);
    assert(dma(0x45,0x400,list_ea,24,4)==SPU_CONTINUE);
    assert(bank.reads==1 && spu_has_pending_dma(&s));
    assert(!memcmp(s.ls+0x400,bank.bytes+0x30,16) && s.ls[0x414]==0x7e);
    assert(channel_op(0xf,21,0)==SPU_CONTINUE && s.reg[1][0]==0);
    assert(channel_op(0xf,25,0)==SPU_CONTINUE && s.reg[1][0]==1);
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==2);
    assert(channel_op(0xd,25,0)==SPU_CONTINUE && s.reg[1][0]==0x10);
    assert(channel_op(0xd,25,99)==SPU_WAIT_LIST && s.pc==0x100 && s.reg[1][0]==99);
    assert(write_ch(2,2)==SPU_CONTINUE && write_ch(21,0x40)==SPU_UNSUPPORTED_DMA);
    assert(write_ch(26,5)==SPU_CONTINUE && bank.reads==1); /* another tag cannot resume */
    assert(write_ch(22,0x30)==SPU_CONTINUE && write_ch(23,0)==SPU_CONTINUE);
    assert(channel_op(0xd,24,0)==SPU_CONTINUE && s.reg[1][0]==0x20); /* tag 4 outstanding */
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==1);
    assert(write_ch(2,1)==SPU_CONTINUE && write_ch(23,2)==SPU_CONTINUE);
    assert(channel_op(0xf,23,0)==SPU_CONTINUE && s.reg[1][0]==0);
    assert(channel_op(0xd,24,99)==SPU_WAIT_TAG);
    assert(write_ch(17,0)==SPU_CONTINUE && write_ch(20,9)==SPU_CONTINUE);
    list_read_item(0x188,0x80000000u,UINT32_MAX); /* skip and stall again */
    assert(write_ch(26,4)==SPU_CONTINUE && bank.reads==1 && spu_has_pending_dma(&s));
    assert(s.ls[0x410]==0x7e && s.ls[0x414]==0x7e && s.ls[0x420]==0x7e);
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==2);
    assert(channel_op(0xd,25,0)==SPU_CONTINUE && s.reg[1][0]==0x10);
    assert(channel_op(0xd,24,99)==SPU_WAIT_TAG && write_ch(2,2)==SPU_CONTINUE);
    list_read_item(0x190,0x80000020u,0x20); /* a final stall flag is ignored */
    assert(write_ch(26,4)==SPU_CONTINUE && bank.reads==2 && !spu_has_pending_dma(&s));
    assert(!memcmp(s.ls+0x410,bank.bytes+0x20,32) && s.ls[0x430]==0x7e);
    assert(channel_op(0xf,25,0)==SPU_CONTINUE && s.reg[1][0]==0);
    assert(channel_op(0xf,21,0)==SPU_CONTINUE && s.reg[1][0]==16);
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==1);
    assert(channel_op(0xd,24,0)==SPU_CONTINUE && s.reg[1][0]==0x30);
}
static void test_dma_write_list(void) {
    uint8_t init[96], want[96], src[80];
    PpuState ppu={0};
    memset(init,0x71,sizeof init); memcpy(want,init,sizeof want);
    for(unsigned i=0;i<sizeof src;i++)src[i]=(uint8_t)(11+2*i);
    memcpy(want+0x10,src,16);
    memcpy(want+0x14,src+0x14,4); /* overlapping later, short write wins */
    memcpy(want+0x40,src+0x20,32);
    assert(ppu_map(&ppu,0x2000,sizeof init,PPU_R|PPU_W,init,sizeof init)==PPU_OK);
    assert(ppu_map(&ppu,0x3000,sizeof init,PPU_R,init,sizeof init)==PPU_OK);
    spu_reset(&s);
    assert(spu_load(&s,0x400,src,sizeof src));
    list_read_item(0x180,16,0x2010);
    list_read_item(0x188,4,0x2014);
    list_read_item(0x190,32,0x2040);
    assert(dma(0x24,0x400,0x180,24,2)==SPU_UNSUPPORTED_DMA && s.pc==0x100);
    spu_attach_ppu(&s,&ppu);
    for(unsigned op=0x24;op<=0x26;op++){
        memcpy(ppu.regions[0].bytes,init,sizeof init);
        uint64_t reserved;
        assert(ppu_load_reserve(&ppu,0x2010,4,&reserved)==PPU_OK);
        list_read_item(0x190,32,0x3000);
        assert(dma(op,0x400,0x180,24,2)==SPU_BAD_DMA && s.pc==0x100);
        assert(ppu.reservation_width==4);
        assert(!memcmp(ppu.regions[0].bytes,init,sizeof init));
        assert(!memcmp(ppu.regions[1].bytes,init,sizeof init));
        list_read_item(0x190,32,0x2040);
        assert(dma(op,0x400,0x180,24,2)==SPU_CONTINUE);
        assert(ppu.reservation_width==0 && !s.mfc.tag_ready);
        assert(!memcmp(ppu.regions[0].bytes,want,sizeof want));
        assert(!memcmp(s.ls+0x400,src,sizeof src));
    }
    ppu_drop(&ppu);
}
static void test_dma_pause_write_list(void) {
    PpuState ppu={0};
    static GroupDma tx;
    uint8_t bytes[64], want[64], src[48];
    memset(bytes,0x71,sizeof bytes);
    for (unsigned i=0;i<sizeof src;i++) src[i]=(uint8_t)(3*i+19);
    assert(ppu_map(&ppu,0x2000,sizeof bytes,PPU_R|PPU_W,bytes,sizeof bytes)==PPU_OK);
    assert(ppu_map(&ppu,0x3000,sizeof bytes,PPU_R,bytes,sizeof bytes)==PPU_OK);
    for (unsigned op=0x24;op<=0x26;op++) {
        memset(&tx,0,sizeof tx);
        tx.ppu=&ppu;
        memcpy(ppu.regions[0].bytes,bytes,sizeof bytes);
        uint64_t reserved;
        assert(ppu_load_reserve(&ppu,0x2010,4,&reserved)==PPU_OK);
        spu_reset(&s);
        spu_attach_ppu(&s,&ppu);
        spu_enable_cooperative_list_resume(&s,false);
        assert(spu_load(&s,0x400,src,sizeof src));
        list_read_item(0x180,0x80000010u,0x2010);
        list_read_item(0x188,0x40000004u,0x2014); /* unread until ack */
        list_read_item(0x190,0x80000010u,0x3000);
        assert(dma(op,0x400,0x180,24,3)==SPU_UNSUPPORTED_DMA);
        assert(!memcmp(ppu.regions[0].bytes,bytes,sizeof bytes) && ppu.reservation_width==4);
        spu_attach_dma_with_list(&s,group_dma_resolve,group_dma_stage_list,&tx);
        spu_enable_cooperative_list_resume(&s,true);
        assert(write_ch(1,2)==SPU_CONTINUE);
        assert(dma(op,0x400,0x180,24,3)==SPU_CONTINUE && spu_has_pending_dma(&s));
        assert(tx.count==1 && tx.used==16 && !memcmp(tx.bytes,src,16));
        assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==2);
        assert(channel_op(0xd,25,0)==SPU_CONTINUE && s.reg[1][0]==8);
        assert(write_ch(2,2)==SPU_CONTINUE && write_ch(26,4)==SPU_CONTINUE && tx.count==1);
        assert(write_ch(22,8)==SPU_CONTINUE && write_ch(23,2)==SPU_CONTINUE);
        assert(channel_op(0xd,24,0)==SPU_WAIT_TAG);
        assert(!memcmp(group_dma_resolve(&tx,0x2010,16,false),src,16));
        assert(!memcmp(ppu.regions[0].bytes,bytes,sizeof bytes) && ppu.reservation_width==4);
        assert(write_ch(26,3)==SPU_BAD_DMA && spu_has_pending_dma(&s) && tx.count==1);
        list_read_item(0x188,4,0x2014);
        memset(s.ls+0x414,0x53,4); /* PUT reads source bytes at segment execution */
        assert(write_ch(26,3)==SPU_BAD_DMA && spu_has_pending_dma(&s) && tx.count==1);
        assert(channel_op(0xd,24,0)==SPU_WAIT_TAG && ppu.reservation_width==4);
        list_read_item(0x190,0x80000010u,0x2030);
        assert(write_ch(26,3)==SPU_CONTINUE && !spu_has_pending_dma(&s) && tx.count==3);
        assert(channel_op(0xf,25,0)==SPU_CONTINUE && s.reg[1][0]==0);
        assert(channel_op(0xd,24,0)==SPU_CONTINUE && s.reg[1][0]==8);
        memcpy(want,bytes,sizeof want);
        memcpy(want+0x10,src,16);
        memset(want+0x14,0x53,4);
        memcpy(want+0x30,src+0x20,16);
        assert(!memcmp(group_dma_resolve(&tx,0x2000,sizeof want,false),want,sizeof want));
        assert(!memcmp(ppu.regions[0].bytes,bytes,sizeof bytes) && ppu.reservation_width==4);
        assert(group_dma_commit(&tx) && !ppu.reservation_width);
        assert(!memcmp(ppu.regions[0].bytes,want,sizeof want));
        assert(!memcmp(ppu.regions[1].bytes,bytes,sizeof bytes));
    }
    ppu_drop(&ppu);
}
static void test_dma_tag_channels(void) {
    spu_reset(&s);
    assert(channel_op(0xf,21,0)==SPU_CONTINUE && s.reg[1][0]==16);
    assert(channel_op(0xf,24,0)==SPU_CONTINUE && s.reg[1][0]==0);
    assert(channel_op(0xd,24,55)==SPU_WAIT_TAG && s.pc==0x100 && s.reg[1][0]==55);
    assert(write_ch(23,3)==SPU_BAD_DMA && s.pc==0x100);
    assert(write_ch(23,1)==SPU_CONTINUE && s.mfc.wait_any);
    assert(channel_op(0xf,24,0)==SPU_CONTINUE && s.reg[1][0]==0);
    const uint32_t mask=UINT32_C(0x80000006);
    assert(write_ch(22,mask)==SPU_CONTINUE && !s.mfc.wait_any);
    assert(channel_op(0xf,24,0)==SPU_CONTINUE && s.reg[1][0]==1);
    assert(channel_op(0xd,12,0)==SPU_CONTINUE && s.reg[1][0]==mask);
    assert(write_ch(22,0)==SPU_CONTINUE); /* previous snapshot unchanged */
    assert(channel_op(0xd,24,0)==SPU_CONTINUE && s.reg[1][0]==mask);
    assert(channel_op(0xd,24,0)==SPU_WAIT_TAG);
    assert(write_ch(23,2)==SPU_CONTINUE);
    assert(channel_op(0xd,24,999)==SPU_CONTINUE && s.reg[1][0]==0);
    assert(write_ch(22,mask)==SPU_CONTINUE);
    assert(write_ch(23,0)==SPU_CONTINUE);
    assert(channel_op(0xd,24,0)==SPU_CONTINUE && s.reg[1][0]==mask);
}

static void test_event_channels(void) {
    const uint32_t mailbox=0x10u,tag=1u,mask=mailbox|tag, tags=0x40000004u;
    spu_reset(&s);
    assert(channel_op(0xd,11,99)==SPU_CONTINUE && s.reg[1][0]==0);
    assert(channel_op(0xf,11,0)==SPU_CONTINUE && s.reg[1][0]==1);
    assert(spu_send(&s,40) && spu_send(&s,41)); /* pending before enabling */
    assert(channel_op(0xf,0,0)==SPU_CONTINUE && s.reg[1][0]==0);
    assert(write_ch(1,mask)==SPU_CONTINUE);
    assert(channel_op(0xd,11,0)==SPU_CONTINUE && s.reg[1][0]==mask);
    assert(channel_op(0xf,0,0)==SPU_CONTINUE && s.reg[1][0]==1);
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==mailbox);
    assert(channel_op(0xd,0,99)==SPU_WAIT_EVENT && s.pc==0x100 && s.reg[1][0]==99);
    assert(write_ch(2,mailbox)==SPU_CONTINUE);
    assert(channel_op(0xd,0,99)==SPU_WAIT_EVENT); /* nonempty is not a new edge */
    assert(channel_op(0xd,29,0)==SPU_CONTINUE && s.reg[1][0]==40);
    assert(channel_op(0xd,29,0)==SPU_CONTINUE && s.reg[1][0]==41);
    assert(spu_send(&s,42));
    assert(write_ch(1,0)==SPU_CONTINUE);
    assert(channel_op(0xf,0,0)==SPU_CONTINUE && s.reg[1][0]==1);
    assert(channel_op(0xd,0,99)==SPU_CONTINUE && s.reg[1][0]==0); /* queued count, now masked */
    assert(write_ch(2,mailbox)==SPU_CONTINUE && write_ch(1,mask)==SPU_CONTINUE);
    assert(channel_op(0xd,0,99)==SPU_WAIT_EVENT);
    assert(channel_op(0xd,29,0)==SPU_CONTINUE && s.reg[1][0]==42);
    assert(spu_send(&s,43));
    assert(write_ch(22,tags)==SPU_CONTINUE && write_ch(23,2)==SPU_CONTINUE);
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==mask);
    assert(write_ch(2,tag)==SPU_CONTINUE); /* another enabled event remains */
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==mailbox);
    assert(write_ch(2,mailbox)==SPU_CONTINUE && write_ch(23,2)==SPU_CONTINUE);
    assert(channel_op(0xd,0,99)==SPU_WAIT_EVENT); /* tag reply was already ready */
    assert(channel_op(0xd,24,0)==SPU_CONTINUE && s.reg[1][0]==tags);
    assert(write_ch(23,2)==SPU_CONTINUE);
    assert(channel_op(0xd,0,0)==SPU_CONTINUE && s.reg[1][0]==tag);
    assert(write_ch(2,tag)==SPU_CONTINUE && channel_op(0xd,0,99)==SPU_WAIT_EVENT);
    assert(channel_op(0xd,29,0)==SPU_CONTINUE && s.reg[1][0]==43);
}

/* Enter the same syscall adapter used by the translated iOS guest. */
static uint64_t memcall(PpuState *p,uint32_t n,uint64_t a,uint64_t b,uint64_t c) {
    p->r[11]=n; p->r[3]=a; p->r[4]=b; p->r[5]=c;
    assert(ppu_lv2_dispatch(p,NULL)==PPU_OK);
    return p->r[3];
}
static void test_user_memory(void) {
    const uint64_t bad=UINT64_C(0xffffffff80010002),fault=UINT64_C(0xffffffff8001000d),
        align=UINT64_C(0xffffffff80010010),nomem=UINT64_C(0xffffffff80010004);
    PpuState p={0}; uint64_t a,b,v,stats;
    const uint32_t slot=0x3000,info=slot+8,limit=0x02000000;
    assert(ppu_map(&p,slot,32,PPU_R|PPU_W,NULL,0)==PPU_OK);
    /* An ELF segment at the nominal first heap address must win. */
    assert(ppu_map(&p,0x10000000,4,PPU_R,NULL,0)==PPU_OK);
    assert(memcall(&p,352,info,0,0)==0);
    assert(ppu_read(&p,info,8,&stats)==PPU_OK && stats==(((uint64_t)limit<<32)|limit));
    assert(ppu_write(&p,slot,4,0xcafef00d)==PPU_OK);
    assert(memcall(&p,348,0,0x200,slot)==align);
    assert(memcall(&p,348,65537,0x200,slot)==align);
    assert(memcall(&p,348,65536,0x100,slot)==bad);
    assert(memcall(&p,348,UINT64_C(0x100000000),0x200,slot)==nomem);
    assert(memcall(&p,348,65536,0x200,0x10000000)==fault); /* read-only */
    assert(memcall(&p,348,65536,0x200,0x10010010)==fault); /* future mapping */
    assert(memcall(&p,352,slot+28,0,0)==fault); /* crossing end cannot partially write */
    assert(ppu_read(&p,slot+28,4,&v)==PPU_OK && v==0);
    assert(ppu_read(&p,slot,4,&v)==PPU_OK && v==0xcafef00d && p.count==2);
    assert(memcall(&p,348,65536,0x200,slot)==0);
    assert(ppu_read(&p,slot,4,&a)==PPU_OK && a==0x10010000);
    assert(memcall(&p,348,1048576,0x400,slot)==0);
    assert(ppu_read(&p,slot,4,&b)==PPU_OK && b%1048576==0 && b>a);
    assert(memcall(&p,352,info,0,0)==0);
    assert(ppu_read(&p,info+4,4,&v)==PPU_OK && v==limit-65536-1048576);
    assert(memcall(&p,348,limit,0,slot)==nomem);
    assert(memcall(&p,349,0x10000000,0,0)==bad); /* not owned */
    assert(memcall(&p,349,a+4,0,0)==bad);
    assert(ppu_write(&p,a+65532,4,42)==PPU_OK);
    assert(ppu_load_reserve(&p,a+65532,4,&v)==PPU_OK && v==42);
    assert(memcall(&p,349,a,0,0)==0 && p.reservation_width==0);
    assert(ppu_read(&p,a+65532,4,&v)==PPU_MEMORY && memcall(&p,349,a,0,0)==bad);
    assert(memcall(&p,348,65536,0x200,slot)==0);
    assert(ppu_read(&p,slot,4,&v)==PPU_OK && v==a);
    assert(ppu_read(&p,a+65532,4,&v)==PPU_OK && v==0); /* fresh even when reused */
    assert(memcall(&p,349,a,0,0)==0 && memcall(&p,349,b,0,0)==0);
    assert(memcall(&p,352,info,0,0)==0);
    assert(ppu_read(&p,info,8,&v)==PPU_OK && v==stats);
    assert(memcall(&p,348,limit,0,slot)==0); /* full budget, default 1 MiB pages */
    assert(memcall(&p,348,65536,0x200,slot)==nomem);
    ppu_drop(&p);
}

int main(void) {
    test_mailbox_program(); test_count_and_fifo(); test_ls(); test_quad_addressing();
    test_vector(); test_vector_selection();
    test_shuffle_bytes();
    test_insertion_controls();
    test_control(); test_subroutine_edges(); test_lv2(); test_user_memory(); test_pad();
    test_dma_round_trip(); test_dma_ordered_commands();
    test_dma_invalidates_ppu_reservation(); test_dma_rejects(); test_dma_high(); test_dma_read_list();
    test_dma_pause_read_list(); test_dma_write_list(); test_dma_pause_write_list();
    test_dma_tag_channels(); test_event_channels();
    puts("cell: 24 SPU/MFC/LV2/CellPad test groups passed");
    return 0;
}
