#ifndef PS3_HOMEBREW_PPU_VMX_H
#define PS3_HOMEBREW_PPU_VMX_H
#include "ppu.h"
#include <string.h>

enum { PPU_VMX_ADDS,PPU_VMX_SUBS,PPU_VMX_AVG,PPU_VMX_AND,PPU_VMX_ANDC,PPU_VMX_OR,PPU_VMX_XOR };
static inline void ppu_vmx_byte(PpuState *s,unsigned d,unsigned a,unsigned b,unsigned op) {
    unsigned sat=0;
    for(unsigned i=0;i<16;i++){
        /* Both input bytes are read before this lane is assigned. */
        const unsigned x=s->v[a][i],y=s->v[b][i];
        unsigned value;
        switch(op){
        case PPU_VMX_ADDS:
            value=x+y;
            if(value>255){value=255;sat=1;}
            break;
        case PPU_VMX_SUBS:
            if(x<y){value=0;sat=1;}else value=x-y;
            break;
        case PPU_VMX_AVG:value=(x+y+1u)>>1;break;
        case PPU_VMX_AND:value=x&y;break;
        case PPU_VMX_ANDC:value=x&~y;break;
        case PPU_VMX_OR:value=x|y;break;
        case PPU_VMX_XOR:value=x^y;break;
        default:return;
        }
        s->v[d][i]=(uint8_t)value;
    }
    s->vscr|=sat;
}
static inline void ppu_vmx_select(PpuState *s,unsigned d,unsigned a,unsigned b,unsigned mask) {
    for(unsigned i=0;i<16;i++){
        const unsigned choice=s->v[mask][i];
        s->v[d][i]=(uint8_t)((s->v[a][i]&~choice)|(s->v[b][i]&choice));
    }
}
static inline void ppu_vmx_mfvscr(PpuState *s,unsigned d) {
    memset(s->v[d],0,16);
    s->v[d][13]=(uint8_t)((s->vscr>>16)&1u);
    s->v[d][15]=(uint8_t)(s->vscr&1u);
}
static inline void ppu_vmx_mtvscr(PpuState *s,unsigned b) {
    /* Only the NJ and sticky SAT bits are defined in this profile. */
    s->vscr=(uint32_t)(s->v[b][13]&1u)<<16 | (uint32_t)(s->v[b][15]&1u);
}
#endif
