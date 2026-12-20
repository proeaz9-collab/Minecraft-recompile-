#ifndef HB_SPU_GROUPS_H
#define HB_SPU_GROUPS_H
#include <stdint.h>

/* Bounded, per-PPU metadata profile. Group creation does not start an SPU. */
enum { PPU_SPU_GROUP_CAP=4, PPU_SPU_THREADS_MAX=6, PPU_SPU_IMAGES_MAX=4 };
typedef struct {
    uint32_t id,image,exit_ready,exit_status;
    uint64_t args[4];
} PpuSpuThread;
struct PpuSpuExecution;
typedef struct {
    uint32_t id,threads,priority,awaiting_join;
    struct PpuSpuExecution *execution;
    PpuSpuThread ready[PPU_SPU_THREADS_MAX];
} PpuSpuGroup;
typedef struct {
    uint8_t *elf;
    uint32_t length,id,entry,segments,refs,open;
} PpuSpuImage;
typedef struct {
    uint32_t max_threads,serial,image_serial;
    PpuSpuGroup slots[PPU_SPU_GROUP_CAP];
    PpuSpuImage images[PPU_SPU_IMAGES_MAX];
} PpuSpuGroups;
#endif
