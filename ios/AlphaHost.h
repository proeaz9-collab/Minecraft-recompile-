#ifndef HB_ALPHA_HOST_H
#define HB_ALPHA_HOST_H
#include "GuestBridge.h"
enum { HB_ALPHA_FRAMES=9, HB_ALPHA_ARGB_BYTES=HB_SCAN_W*HB_SCAN_H*4 };
bool hb_alpha_step(HBGuestMachine *m,unsigned step,uint64_t *result,HBScanout *scanout);
bool hb_alpha_argb(const HBScanout *scanout,uint8_t *out,size_t bytes);
/* Present source RGB without compositing source alpha a second time. */
bool hb_alpha_preview(const HBScanout *scanout,uint8_t *out,size_t bytes);
#endif
