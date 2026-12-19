#ifndef HB_RSX_QUEUE_H
#define HB_RSX_QUEUE_H
#include "RSXScene.h"
#include "ppu.h"
/* One guest RAM pushbuffer + {PUT, GET, REF}. IO offsets and PPU addresses
 * are distinct. Only a bounded, synchronous single-draw profile is modeled. */
enum { HB_QUEUE_MIN=64, HB_QUEUE_MAX=16384, HB_QUEUE_WORD_BUDGET=1024 };
enum { HB_SCAN_W=16, HB_SCAN_H=9, HB_LOCAL_BYTES=65536 };
#define HB_LOCAL_BASE UINT32_C(0xc0000000)
typedef struct { bool valid; uint32_t offset,pitch; } HBDisplaySlot;
typedef struct { bool valid; uint8_t id; uint32_t argb[HB_SCAN_W*HB_SCAN_H]; } HBScanout;
typedef struct {
    bool bound,gcm,local_mapped,flip_pending;
    HBDisplaySlot slots[8]; unsigned active_id; uint64_t flips,surface_clears,surface_clear_pixels,surface_triangles,surface_fragments,texture_draws,texture_samples,local_texture_draws;
    uint64_t alpha_rejected;
    uint64_t flip_status_reads,flip_status_resets;
    uint32_t ctrl,base,size,io,get,mem_base,mem_io,mem_size;
    uint64_t drains,wraps,array_frames,vertices_fetched,indexed_frames,indices_fetched;
} HBRSXQueue;
enum { HB_GCM_INIT=0x4b00,HB_GCM_CONTROL=0x4b01,HB_GCM_TO_OFFSET=0x4b02,
       HB_GCM_CONFIG=0x4b03,HB_GCM_DISPLAY=0x4b04,HB_GCM_FLIP=0x4b05,HB_GCM_ACTIVE=0x4b06,
       HB_GCM_FLIP_STATUS=0x4b07,HB_GCM_RESET_FLIP_STATUS=0x4b08 };
int hb_display_call(HBRSXQueue *q,PpuState *s,HBScanout *image);
int hb_gcm_call(HBRSXQueue *q,PpuState *s);
bool hb_rsx_queue_bind(HBRSXQueue *q,PpuState *s,uint64_t ctrl,uint64_t base,uint64_t size,uint64_t io);
typedef struct { bool has_scene,has_clear; uint32_t argb; HBScene scene; } HBQueueFrame;
bool hb_rsx_queue_drain(HBRSXQueue *q,PpuState *s,HBQueueFrame *out);
#endif
