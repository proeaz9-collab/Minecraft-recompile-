#ifndef HB_CELL_ROFS_H
#define HB_CELL_ROFS_H
#include "../ppu.h"
enum { CELL_FS_ASSETS=16, CELL_FS_FDS=8, CELL_FS_FILE_MAX=1048576 };
typedef struct { const char *name; const uint8_t *bytes; size_t length; } CellAsset;
typedef struct {
    uint64_t offset;
    unsigned asset; /* 1-based asset index or directory sentinel */
    unsigned anchor, prefix; /* directory: mounted name index (0 for root), prefix bytes */
} CellFsHandle;
typedef struct {
    CellAsset assets[CELL_FS_ASSETS]; unsigned count;
    CellFsHandle fd[CELL_FS_FDS];
} CellFs;
/* The host owns immutable name and bytes for the lifetime of this mount. */
int cell_fs_mount(CellFs *fs,const char *name,const void *bytes,size_t length);
void cell_fs_close_all(CellFs *fs);
uint32_t cell_fs_call(PpuState *s,CellFs *fs);
/* Resolve one guest pathname against mounted original data only (no host filesystem). */
uint32_t cell_fs_view(PpuState *s,const CellFs *fs,uint64_t path,const CellAsset **result);
#endif
