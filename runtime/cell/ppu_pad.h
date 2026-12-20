#ifndef HB_PPU_PAD_H
#define HB_PPU_PAD_H
#include "../ppu.h"
#include "pad.h"
/* Internal adapter traps for imported sys_io functions, not PS3 syscalls. */
enum { HB_IO_PAD_INIT=0x4a00, HB_IO_PAD_READ=0x4a01, HB_IO_PAD_END=0x4a02, HB_IO_PAD_INFO2=0x4a03 };
enum { HB_PAD_INFO_PORTS=7, HB_PAD_INFO2_BYTES=124 };
typedef struct { unsigned max_ports; bool connected, assignment_changed; HbPadPort port0; } HbPadService;
/* Record a host tick's connection transition even if the guest doesn't poll. */
void hb_ppu_pad_snapshot(HbPadService *service,const HbPadSample *sample);
int hb_ppu_pad_call(PpuState *s,HbPadService *service,const HbPadSample *sample);
#endif
