#include "RSXClear.h"
static uint32_t get32(const uint8_t *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
bool hb_rsx_clear(const uint8_t *p, size_t bytes, uint32_t *out) {
    if (!p || !out || (bytes%4)) return false;
    bool color=false, clear=false; uint32_t value=0;
    while (bytes) {
        uint32_t h=get32(p); p+=4; bytes-=4;
        unsigned count=(h>>18)&0x7ffu, method=h&0x1ffcu;
        /* Normal increasing method packets only; forbid foreign subchannel,
         * jump/call and all reserved bits. */
        if (clear || !count || count>bytes/4 || (h&~UINT32_C(0x1ffc1ffc))) return false;
        for (unsigned i=0;i<count;i++,method+=4,p+=4,bytes-=4) {
            uint32_t v=get32(p);
            if (method==0x1d90 && !clear) { value=v; color=true; }
            else if (method==0x1d94 && v==0xf0u && color && !clear) clear=true;
            else return false;
        }
    }
    if (!clear) return false;
    *out=value; return true;
}
