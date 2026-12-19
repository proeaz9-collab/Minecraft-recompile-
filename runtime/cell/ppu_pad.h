#ifndef HB_PPU_PAD_H
#define HB_PPU_PAD_H
#include "../ppu.h"
#include "pad.h"
/* Internal adapter traps for imported sys_io functions, not PS3 syscalls. */
enum { HB_IO_PAD_INIT=0x4a00, HB_IO_PAD_READ=0x4a01, HB_IO_PAD_END=0x4a02 };
typedef struct { unsigned max_ports; HbPadPort port0; } HbPadService;
int hb_ppu_pad_call(PpuState *s,HbPadService *service,const HbPadSample *sample);
#endif
