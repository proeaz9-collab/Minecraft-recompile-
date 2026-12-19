#include "HostSurface.h"
#include <math.h>

static float clamp(float v, float lo, float hi) {
    if (!isfinite(v)) return lo;
    return fminf(hi, fmaxf(lo, v));
}

void hb_touch(HBPointer *p, float x, float y) {
    if (p) { p->x=clamp(x,0,1); p->y=clamp(y,0,1); }
}
bool hb_pad(HBPointer *p, float dx, float dy, bool button, float seconds) {
    if (!p) return false;
    float dt=clamp(seconds,0,.1f);
    dx=isfinite(dx) && fabsf(dx)>.12f ? clamp(dx,-1,1) : 0;
    dy=isfinite(dy) && fabsf(dy)>.12f ? clamp(dy,-1,1) : 0;
    hb_touch(p,p->x+dx*dt,p->y-dy*dt);
    bool edge=button && !p->down;
    p->down=button;
    return edge;
}

bool hb_frame(const HBPointer *p, uint64_t result, uint8_t *bgra, size_t bytes) {
    if (!p || !bgra || bytes < (size_t)HB_WIDTH*HB_HEIGHT*4) return false;
    const int px=(int)(clamp(p->x,0,1)*(HB_WIDTH-1));
    const int py=(int)(clamp(p->y,0,1)*(HB_HEIGHT-1));
    for (int y=0;y<HB_HEIGHT;y++) for (int x=0;x<HB_WIDTH;x++) {
        int dx=x-px, dy=y-py;
        const bool mark=dx*dx+dy*dy<=16;
        uint8_t *q=bgra+((size_t)y*HB_WIDTH+x)*4;
        q[0]=mark ? 246 : (uint8_t)(39+x/5);
        q[1]=mark ? 226 : (uint8_t)(24+y/3);
        q[2]=mark ? 82 : (uint8_t)(13+((result & 31u) ^ ((x/16 + y/16) & 1)));
        q[3]=255;
    }
    return true;
}
bool hb_scanout_bgra(const uint32_t *argb,size_t pixels,uint8_t *bgra,size_t bytes) {
    enum { SW=16, SH=9 };
    if(!argb || pixels!=SW*SH || !bgra || bytes<(size_t)HB_WIDTH*HB_HEIGHT*4)return false;
    for(unsigned y=0;y<HB_HEIGHT;y++)for(unsigned x=0;x<HB_WIDTH;x++){
        const uint32_t p=argb[(y*SH/HB_HEIGHT)*SW+x*SW/HB_WIDTH];
        uint8_t *q=bgra+((size_t)y*HB_WIDTH+x)*4;
        q[0]=(uint8_t)p;q[1]=(uint8_t)(p>>8);q[2]=(uint8_t)(p>>16);q[3]=(uint8_t)(p>>24);
    }
    return true;
}

bool hb_marker_probe_input(unsigned step,float *x,float *y,bool *pressed){
    static const struct {float x,y;bool pressed;} input[HB_MARKER_STEPS]={
        {.5f,.5f,false},{0,0,false},{1,1,true},{1,1,true},{1,1,false},{.25f,.75f,false}
    };
    if(step>=HB_MARKER_STEPS || !x || !y || !pressed)return false;
    *x=input[step].x;*y=input[step].y;*pressed=input[step].pressed;
    return true;
}
bool hb_tone(float *s, size_t capacity) {
    if (!s || capacity<HB_TONE_SAMPLES) return false;
    for (int i=0;i<HB_TONE_SAMPLES;i++) {
        float envelope=sinf(3.14159265f*(float)i/(HB_TONE_SAMPLES-1));
        s[i]=.16f*envelope*envelope*sinf(6.28318531f*440*(float)i/HB_TONE_RATE);
    }
    return true;
}
