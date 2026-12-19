#ifndef HB_HOST_SURFACE_H
#define HB_HOST_SURFACE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Synthetic diagnostic: these coordinates and pixels are host-side, not a PS3 ABI. */
enum { HB_WIDTH=256, HB_HEIGHT=144, HB_TONE_RATE=48000, HB_TONE_SAMPLES=4800 };
typedef struct { float x, y; bool down; } HBPointer;

void hb_touch(HBPointer *p, float x, float y);
bool hb_pad(HBPointer *p, float horizontal, float vertical, bool button, float seconds);
bool hb_frame(const HBPointer *p, uint64_t result, uint8_t *bgra, size_t bytes);
bool hb_tone(float *samples, size_t capacity);
#endif
