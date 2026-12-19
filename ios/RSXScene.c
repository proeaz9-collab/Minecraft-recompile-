#include "RSXScene.h"
#include "HostSurface.h"
#include <stddef.h>
_Static_assert(sizeof(HBMetalVertex)==16 && offsetof(HBMetalVertex,argb)==12,"Metal packed XYZ/color layout");

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}
bool hb_scene_decode(const uint8_t *bytes,size_t length,HBScene *output) {
    if(!bytes||!output||length<12 || be32(bytes)!=UINT32_C(0x48425343))return false;
    const unsigned count=be32(bytes+4);
    if(count<3 || count>HB_SCENE_MAX_VERTICES || count%3 || length!=12+(size_t)count*12 ||
       be32(bytes+length-4)!=UINT32_C(0x4842454e))return false;
    HBScene pending={.count=count};
    for(unsigned i=0;i<count;i++){
        const uint8_t *p=bytes+8+i*12;
        uint32_t x=be32(p),y=be32(p+4),argb=be32(p+8);
        if(x>HB_WIDTH || y>HB_HEIGHT || (argb>>24)!=255)return false;
        pending.v[i]=(HBSceneVertex){(uint16_t)x,(uint16_t)y,0,argb};
    }
    *output=pending;
    return true;
}
bool hb_scene_metal_vertices(const HBScene *s,HBMetalVertex *out,size_t capacity) {
    if(!s||!out||s->count<3||s->count%3||s->count>HB_SCENE_MAX_VERTICES||capacity<s->count)return false;
    for(unsigned i=0;i<s->count;i++) {
        HBSceneVertex v=s->v[i];
        out[i]=(HBMetalVertex){2.f*v.x/HB_WIDTH-1.f,1.f-2.f*v.y/HB_HEIGHT,v.z,v.argb};
    }
    return true;
}

bool hb_rsx_immediate(const uint8_t *bytes,size_t length,HBScene *out) {
    if(!bytes || !out || !length || length%4 || length>HB_RSX_DRAW_MAX) return false;
    HBScene pending={0};
    uint32_t color=0;
    unsigned phase=0; /* before, inside, ended */
    bool has_color=false;
    while(length) {
        uint32_t h=be32(bytes); bytes+=4; length-=4;
        unsigned count=(h>>18)&0x7ff,method=h&0x1ffc;
        bool repeated=(h&UINT32_C(0x40000000))!=0;
        if(phase==2 || !count || count>length/4 || (h&~UINT32_C(0x5ffc1ffc))) return false;
        for(unsigned i=0;i<count;i++,bytes+=4,length-=4) {
            uint32_t word=be32(bytes);
            if(method==0x1808) { /* NV4097_SET_BEGIN_END */
                if(!phase && word==5)phase=1; /* triangles */
                else if(phase==1 && !word && pending.count && !(pending.count%3))phase=2;
                else return false;
            } else if(phase==1 && method==0x194c) { /* 4UB, attribute 3 */
                color=(word&UINT32_C(0xff00ff00))|((word&255)<<16)|((word>>16)&255);
                has_color=true;
            } else if(phase==1 && method==0x1900 && has_color) { /* 2I, attribute 0 */
                unsigned x=word&65535,y=word>>16;
                if(x>HB_WIDTH || y>HB_HEIGHT || pending.count==HB_SCENE_MAX_VERTICES)return false;
                pending.v[pending.count++]=(HBSceneVertex){(uint16_t)x,(uint16_t)y,0,color};
            } else return false;
            if(!repeated) method+=4;
        }
    }
    if(phase!=2)return false;
    *out=pending;
    return true;
}
