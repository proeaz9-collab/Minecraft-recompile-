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
bool hb_tone(float *s, size_t capacity) {
    if (!s || capacity<HB_TONE_SAMPLES) return false;
    for (int i=0;i<HB_TONE_SAMPLES;i++) {
        float envelope=sinf(3.14159265f*(float)i/(HB_TONE_SAMPLES-1));
        s[i]=.16f*envelope*envelope*sinf(6.28318531f*440*(float)i/HB_TONE_RATE);
    }
    return true;
}
