#ifndef HB_SPU_GROUPS_H
#define HB_SPU_GROUPS_H
#include <stdint.h>

/* Bounded, per-PPU metadata profile. Group creation does not start an SPU. */
enum { PPU_SPU_GROUP_CAP=4, PPU_SPU_THREADS_MAX=6 };
typedef struct {uint32_t id,threads,priority;} PpuSpuGroup;
typedef struct {
    uint32_t max_threads,serial;
    PpuSpuGroup slots[PPU_SPU_GROUP_CAP];
} PpuSpuGroups;
#endif
