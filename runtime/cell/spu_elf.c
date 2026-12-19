#include "spu_elf.h"
#include <stdlib.h>
#include <string.h>

#include "spu_elf_layout.h"

SpuElfResult spu_load_elf(Spu *s,const void *bytes,size_t n){
    SpuElfLayout layout;const uint8_t *p=bytes;
    if(!s)return SPU_ELF_BAD_HEADER;
    const SpuElfResult checked=spu_elf_inspect(bytes,n,&layout);
    if(checked!=SPU_ELF_OK)return checked;
    uint8_t *image = calloc(SPU_LS_SIZE,1);
    if (!image) return SPU_ELF_ALLOC;
    for (unsigned i=0;i<layout.count;i++) {
        const SpuElfSegment r = layout.segments[i];
        if (r.filesz) memcpy(image+r.start,p+r.offset,r.filesz);
    }
    image[STACK_FRAME+1] = (uint8_t)(STACK_CHAIN >> 16);
    image[STACK_FRAME+2] = (uint8_t)(STACK_CHAIN >> 8);
    image[STACK_FRAME+3] = (uint8_t)STACK_CHAIN;
    spu_reset(s);
    memcpy(s->ls,image,SPU_LS_SIZE);
    free(image);
    s->pc = layout.entry;
    s->reg[1][0] = STACK_FRAME;
    return SPU_ELF_OK;
}
const char *spu_elf_error(SpuElfResult result) {
    switch (result) {
        case SPU_ELF_OK: return "loaded";
        case SPU_ELF_BAD_HEADER: return "invalid or truncated SPU ELF32 big-endian header";
        case SPU_ELF_BAD_SEGMENT: return "invalid, overlapping or out-of-bounds load segment";
        case SPU_ELF_BAD_ENTRY: return "entry is not an aligned, file-backed executable instruction";
        case SPU_ELF_UNSUPPORTED: return "only plain static SPU ELF executables are supported";
        case SPU_ELF_ALLOC: return "out of memory";
    }
    return "unknown ELF error";
}
