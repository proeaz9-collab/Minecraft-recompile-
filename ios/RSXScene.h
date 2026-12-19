#ifndef HB_RSX_SCENE_H
#define HB_RSX_SCENE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Project-local RSX-like flat triangle stream; not a general PS3 GPU command set. */
enum { HB_SCENE_MAX_VERTICES=240, HB_SCENE_WIRE_MAX=12+HB_SCENE_MAX_VERTICES*12 };
typedef struct { float x,y,z; uint32_t argb; } HBSceneVertex;
typedef struct {
    unsigned count;
    bool depth_test,depth_write;
    HBSceneVertex v[HB_SCENE_MAX_VERTICES];
} HBScene;
typedef struct { float x,y,z; uint32_t argb; } HBMetalVertex;
/* Supported NV4097 immediate draw subset. Caller supplies the FIFO words,
 * not a DMA/MMIO device. Fixed host shader binds attr0=xy, attr3=rgba. */
enum { HB_RSX_DRAW_MAX=16+16*HB_SCENE_MAX_VERTICES };
bool hb_rsx_immediate(const uint8_t *bytes,size_t length,HBScene *output);
bool hb_scene_decode(const uint8_t *bytes,size_t length,HBScene *output);
bool hb_scene_metal_vertices(const HBScene *scene,HBMetalVertex *output,size_t capacity);
#endif
