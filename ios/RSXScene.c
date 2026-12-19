#include "RSXScene.h"
#include "HostSurface.h"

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
        pending.v[i]=(HBSceneVertex){(uint16_t)x,(uint16_t)y,argb};
    }
    *output=pending;
    return true;
}
bool hb_scene_metal_vertices(const HBScene *s,HBMetalVertex *out,size_t capacity) {
    if(!s||!out||s->count<3||s->count%3||s->count>HB_SCENE_MAX_VERTICES||capacity<s->count)return false;
    for(unsigned i=0;i<s->count;i++) {
        HBSceneVertex v=s->v[i];
        out[i]=(HBMetalVertex){2.f*v.x/HB_WIDTH-1.f,1.f-2.f*v.y/HB_HEIGHT,v.argb};
    }
    return true;
}
