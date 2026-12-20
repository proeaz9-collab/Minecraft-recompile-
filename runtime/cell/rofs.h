#ifndef HB_CELL_ROFS_H
#define HB_CELL_ROFS_H
#include "../ppu.h"
#include <stdbool.h>
enum { CELL_FS_ASSETS=16, CELL_FS_FDS=8, CELL_FS_FILE_MAX=1048576 };
enum { CELL_SAVE_CAP=65536 };
#define CELL_SAVE_PATH "/dev_hdd0/home/00000001/savedata/HOMEBREWAOT/state.bin"
/* Optional, host-owned save slot. Flush returns true after replacement has
 * committed, or false if previous bytes were preserved. */
typedef int (*CellSaveFlush)(void *context,const uint8_t *bytes,size_t length);
typedef struct {
    uint8_t stable[CELL_SAVE_CAP], staged[CELL_SAVE_CAP];
    size_t length, pending_length;
    bool exists, pending;
    CellSaveFlush flush;
    void *context;
} CellSaveSlot;
typedef struct { const char *name; const uint8_t *bytes; size_t length; } CellAsset;
typedef struct {
    uint64_t offset;
    unsigned asset; /* 1-based asset index or directory sentinel */
    unsigned anchor, prefix; /* directory: mounted name index (0 for root), prefix bytes */
    unsigned access; /* save slot only: 0 read, 1 write, 2 read/write */
} CellFsHandle;
typedef struct {
    CellAsset assets[CELL_FS_ASSETS]; unsigned count;
    CellFsHandle fd[CELL_FS_FDS];
    CellSaveSlot *save; /* NULL by default; no writable namespace */
} CellFs;
/* The host owns immutable name and bytes for the lifetime of this mount. */
int cell_fs_mount(CellFs *fs,const char *name,const void *bytes,size_t length);
void cell_fs_close_all(CellFs *fs);
/* Finish a validated guest step. An open writer cannot publish. A guest
 * fault discards staged bytes; a host write failure fails the step. */
bool cell_fs_finish_step(CellFs *fs,bool success);
uint32_t cell_fs_call(PpuState *s,CellFs *fs);
/* Resolve one guest pathname against mounted original data only (no host filesystem). */
uint32_t cell_fs_view(PpuState *s,const CellFs *fs,uint64_t path,const CellAsset **result);
#endif
