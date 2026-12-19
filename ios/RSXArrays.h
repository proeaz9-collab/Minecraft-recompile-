#ifndef HB_RSX_ARRAYS_H
#define HB_RSX_ARRAYS_H
#include "RSXScene.h"
#include "ppu.h"
/* Limited main-memory vertex array profile inside the existing guest IO
 * aperture: attr0=F32x2 pixel position, attr3=U8x4 RGBA, optional big-endian U16/U32 indices. */
bool hb_rsx_arrays(const uint8_t *commands,size_t length,PpuState *s,
                   uint32_t base,uint32_t io,uint32_t size,HBScene *out,unsigned *index_reads);
/* Native tex0 attribute for the bounded local textured target only. */
typedef struct { uint16_t u,v; } HBTextureUV;
bool hb_rsx_textured_arrays(const uint8_t *commands,size_t length,PpuState *s,
                            uint32_t base,uint32_t io,uint32_t size,HBScene *out,unsigned *index_reads,
                            HBTextureUV uv[HB_SCENE_MAX_VERTICES]);
#endif
