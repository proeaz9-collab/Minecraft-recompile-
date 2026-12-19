#ifndef HB_SPU_JOB_H
#define HB_SPU_JOB_H
#include "ppu.h"
/* Opt-in project smoke ABI only, not an LV2 syscall or a libspurs function. */
enum { HB_SPU_JOB_OK=0, HB_SPU_JOB_ARGS=1, HB_SPU_JOB_ELF=2, HB_SPU_JOB_RUN=3 };
unsigned hb_spu_job(PpuState *ppu,uint64_t image,uint64_t image_size,uint64_t block);
#endif
