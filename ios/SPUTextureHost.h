#ifndef HB_SPU_TEXTURE_HOST_H
#define HB_SPU_TEXTURE_HOST_H
#include "GuestBridge.h"
enum { HB_SPU_TEXTURE_STEPS=3, HB_SPU_TEXTURE_PALETTE_BYTES=16, HB_SPU_TEXTURE_WORKER_BYTES=484 };
/* Read-only views owned by the caller for the machine's lifetime. */
bool hb_spu_texture_mount(HBGuestMachine *m,const void *palette,size_t palette_bytes,
                          const void *worker,size_t worker_bytes);
/* Step 1–3 must produce exactly one public flip each. Step 4 must terminate. */
bool hb_spu_texture_step(HBGuestMachine *m,unsigned step,uint64_t *result,HBScanout *scanout);
#endif
