#ifndef HB_RSX_CLEAR_H
#define HB_RSX_CLEAR_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* A deliberately small NV4097 subchannel-0 pushbuffer reader. One color
 * clear per call, no jumps, masks, stencil, surfaces, shaders or drawing. */
bool hb_rsx_clear(const uint8_t *words_be, size_t bytes, uint32_t *out_argb);
#endif
