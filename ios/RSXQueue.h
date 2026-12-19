#ifndef HB_RSX_QUEUE_H
#define HB_RSX_QUEUE_H
#include "RSXScene.h"
#include "ppu.h"
/* One guest RAM pushbuffer + {PUT, GET, REF}. IO offsets and PPU addresses
 * are distinct. Only a bounded, synchronous single-draw profile is modeled. */
enum { HB_QUEUE_MIN=64, HB_QUEUE_MAX=16384, HB_QUEUE_WORD_BUDGET=1024 };
typedef struct {
    bool bound,gcm;
    uint32_t ctrl,base,size,io,get,mem_base,mem_io,mem_size;
    uint64_t drains,wraps,array_frames,vertices_fetched,indexed_frames,indices_fetched;
} HBRSXQueue;
enum { HB_GCM_INIT=0x4b00,HB_GCM_CONTROL=0x4b01,HB_GCM_TO_OFFSET=0x4b02 };
int hb_gcm_call(HBRSXQueue *q,PpuState *s);
bool hb_rsx_queue_bind(HBRSXQueue *q,PpuState *s,uint64_t ctrl,uint64_t base,uint64_t size,uint64_t io);
typedef struct { bool has_scene,has_clear; uint32_t argb; HBScene scene; } HBQueueFrame;
bool hb_rsx_queue_drain(HBRSXQueue *q,PpuState *s,HBQueueFrame *out);
#endif
