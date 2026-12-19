#ifndef HOME_BREW_VMX_RGBA_FILTER_H
#define HOME_BREW_VMX_RGBA_FILTER_H

#include <altivec.h>
typedef vector unsigned char HBVmxStrip;

/* Four original RGBA pixels. Keep the first strip's alpha, blend its RGB
 * with the second strip, and exercise aligned-down VMX memory accesses. */
static __attribute__((noinline)) void hb_vmx_filter(unsigned char *out,
                                                   const unsigned char *a,
                                                   const unsigned char *b) {
    static _Alignas(16) const unsigned char alpha[16]=
        {0,0,0,255,0,0,0,255,0,0,0,255,0,0,0,255};
    HBVmxStrip va=vec_ld(5,a),vb=vec_ld(11,b);
    HBVmxStrip high=vec_adds(va,vb),low=vec_subs(va,vb);
    HBVmxStrip color=vec_avg(high,low);
    vec_st(vec_sel(color,va,vec_ld(3,alpha)),7,out);
}
#endif
