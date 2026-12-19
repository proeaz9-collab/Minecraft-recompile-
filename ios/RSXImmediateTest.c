#include "RSXScene.h"
#include <assert.h>
#include <string.h>

static void put(uint8_t *p,uint32_t v) {
    p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;
}
static void rejected(uint8_t *v,size_t n) {
    HBScene out={.count=42};
    assert(!hb_rsx_immediate(v,n,&out) && out.count==42);
}

int main(void) {
    /* Independent fixture: ordinary begin triangles, RGBA(0x11,0x22,0x33,0xff),
     * three packed (s16 x,y) values with a non-incrementing method, END. */
    const uint32_t words[]={0x00041808,5,0x0004194c,0xff332211,
                           0x400c1900,0x00090007,0x002f0054,0x00900100,0x00041808,0};
    uint8_t data[HB_RSX_DRAW_MAX+4]={0};size_t n=sizeof words;
    for(size_t i=0;i<sizeof words/sizeof *words;i++)put(data+i*4,words[i]);
    HBScene s={0};assert(hb_rsx_immediate(data,n,&s) && s.count==3);
    assert(s.v[0].x==7 && s.v[0].y==9 && s.v[1].x==84 && s.v[1].y==47);
    assert(s.v[2].x==256 && s.v[2].y==144 && s.v[2].argb==0xff112233);
    rejected(data,n-8);rejected(data,n-1);rejected(data,n+4);
    put(data+16,0x40081900);rejected(data,n); /* incomplete primitive */
    put(data+16,words[4]);put(data+20,0xffff0000);rejected(data,n); /* outside viewport */
    put(data+20,words[5]);put(data,0x00043808);rejected(data,n); /* nonzero subchannel */
    put(data,0x20041808);rejected(data,n); /* control packet */
    put(data,words[0]);put(data+8,0x00041948);rejected(data,n); /* unbound attribute */
    put(data+8,words[2]);put(data+16,0x40041900|(240u<<18));
    /* 241 repeated vertices fit the byte cap but exceed the vertex cap. */
    for(unsigned i=0;i<241;i++)put(data+20+4*i,0);
    put(data+20+241*4,0x41808);put(data+24+241*4,0);
    rejected(data,28+241*4);
    return 0;
}
