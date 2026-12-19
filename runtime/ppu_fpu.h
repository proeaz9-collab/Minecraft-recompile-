#ifndef PS3_HOMEBREW_PPU_FPU_H
#define PS3_HOMEBREW_PPU_FPU_H
/*
 * Scalar data-path helpers for the ordinary fixed, nearest-even homebrew
 * profile. FPSCR rounding control and exception/status delivery are not modeled.
 */
#include "ppu.h"
#include <float.h>
#include <math.h>
#include <string.h>

_Static_assert(FLT_RADIX==2 && FLT_MANT_DIG==24 && FLT_MAX_EXP==128 && sizeof(float)==4,
               "homebrew FPU requires IEEE binary32");
_Static_assert(DBL_MANT_DIG==53 && DBL_MAX_EXP==1024 && sizeof(double)==8,
               "homebrew FPU requires IEEE binary64");

static inline double ppu_f64(uint64_t bits) { double v; memcpy(&v,&bits,sizeof v); return v; }
static inline uint64_t ppu_fbits(double v) { uint64_t bits; memcpy(&bits,&v,sizeof bits); return bits; }
static inline double ppu_f32(uint32_t bits) { float v; memcpy(&v,&bits,sizeof v); return (double)v; }
static inline uint32_t ppu_f32bits(double v) { float f=(float)v; uint32_t b; memcpy(&b,&f,sizeof b); return b; }
static inline uint64_t ppu_fma64(uint64_t raw_a,uint64_t raw_c,uint64_t raw_b,
                                int subtract,int negate) {
    const double a=ppu_f64(raw_a), c=ppu_f64(raw_c), b=ppu_f64(raw_b);
    const double result=fma(a,c,subtract && !isnan(b) ? -b : b);
    /* Negate after rounding, without deliberately flipping a NaN sign. */
    return ppu_fbits(negate && !isnan(result) ? -result : result);
}
static inline uint64_t ppu_fctiwz(double v) {
    /* Power defines low 32 result bits; pick a stable fill for undefined upper bits. */
    uint32_t low;
    if (v!=v || v<=-2147483648.0) low=UINT32_C(0x80000000);
    else if (v>=2147483647.0) low=UINT32_C(0x7fffffff);
    else low=(uint32_t)(int32_t)v;
    return UINT64_C(0xfff8000000000000) | low;
}
static inline uint64_t ppu_fcfid(uint64_t raw) {
    double value = raw >> 63 ? -(double)(UINT64_C(0)-raw) : (double)raw;
    return ppu_fbits(value);
}
static inline void ppu_fcmpu(PpuState *s,unsigned field,uint64_t raw_a,uint64_t raw_b) {
    const double a=ppu_f64(raw_a), b=ppu_f64(raw_b);
    const unsigned slot=(7-field)*4;
    uint32_t cr=(a<b)?8u:((a>b)?4u:((a==b)?2u:1u));
    s->cr=(s->cr&~(15u<<slot))|(cr<<slot);
}
#endif
