#ifndef HOMEBREW_CELL_SPU_ELF_H
#define HOMEBREW_CELL_SPU_ELF_H
#include "spu.h"
typedef enum {
    SPU_ELF_OK, SPU_ELF_BAD_HEADER, SPU_ELF_BAD_SEGMENT, SPU_ELF_BAD_ENTRY,
    SPU_ELF_UNSUPPORTED, SPU_ELF_ALLOC
} SpuElfResult;
/* Validate and load a static ELF32-BE ET_EXEC for EM_SPU. On success, reset
 * architectural state (including the old DMA binding) and enter e_entry.
 * On failure, leave the SPU intact. File bytes may reside in s->ls. */
SpuElfResult spu_load_elf(Spu *s, const void *file, size_t length);
const char *spu_elf_error(SpuElfResult result);
#endif
