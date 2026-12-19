#include "spu_elf.h"
#include <stdlib.h>
#include <string.h>

enum {
    ELF_HEADER = 52, PROGRAM_HEADER = 32, MAX_HEADERS = 64,
    STACK_FRAME = SPU_LS_SIZE - 48, STACK_CHAIN = SPU_LS_SIZE - 16,
    PT_NULL = 0, PT_LOAD = 1, PT_NOTE = 4, PF_X = 1
};
typedef struct { uint32_t offset, start, filesz, memsz; } Segment;
static uint32_t be16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }
static uint32_t be32(const uint8_t *p) {
    return (be16(p) << 16) | be16(p + 2);
}
SpuElfResult spu_load_elf(Spu *s, const void *bytes, size_t n) {
    const uint8_t *p = bytes;
    if (!s || !p || n < ELF_HEADER || memcmp(p, "\x7f" "ELF", 4) ||
        p[4] != 1 || p[5] != 2 || p[6] != 1 || be32(p+20) != 1 ||
        be16(p+40) != ELF_HEADER || be16(p+42) != PROGRAM_HEADER)
        return SPU_ELF_BAD_HEADER;
    if (be16(p+16) != 2 || be16(p+18) != 23 || be32(p+36) != 0)
        return SPU_ELF_UNSUPPORTED;

    const uint32_t entry = be32(p+24), phoff = be32(p+28), phnum = be16(p+44);
    if (!phnum || phoff < ELF_HEADER || phoff > n ||
        phnum > (n-phoff)/PROGRAM_HEADER)
        return SPU_ELF_BAD_HEADER;
    if (phnum > MAX_HEADERS) return SPU_ELF_UNSUPPORTED;
    if (entry > SPU_LS_SIZE - 4 || entry % 4) return SPU_ELF_BAD_ENTRY;

    Segment segments[MAX_HEADERS];
    unsigned count = 0;
    bool executable_entry = false;
    for (unsigned i=0;i<phnum;i++) {
        const uint8_t *ph = p + phoff + i*PROGRAM_HEADER;
        const uint32_t type = be32(ph);
        if (type == PT_NULL || type == PT_NOTE) continue;
        if (type != PT_LOAD) return SPU_ELF_UNSUPPORTED;

        const Segment r = {be32(ph+4),be32(ph+8),be32(ph+16),be32(ph+20)};
        const uint32_t flags = be32(ph+24), align = be32(ph+28);
        if (flags & ~7u) return SPU_ELF_UNSUPPORTED;
        if ((align > 1 && ((align & (align-1)) || ((r.start ^ r.offset) & (align-1)))) ||
            r.offset > n || r.filesz > n-r.offset || r.filesz > r.memsz ||
            r.start > STACK_FRAME || r.memsz > STACK_FRAME-r.start)
            return SPU_ELF_BAD_SEGMENT;
        if (!r.memsz) continue;
        for (unsigned j=0;j<count;j++) {
            const Segment a = segments[j];
            if (r.start < a.start + a.memsz && a.start < r.start + r.memsz)
                return SPU_ELF_BAD_SEGMENT;
        }
        if ((flags & PF_X) && entry >= r.start && r.filesz >= 4 &&
            entry-r.start <= r.filesz-4) executable_entry = true;
        segments[count++] = r;
    }
    if (!executable_entry) return SPU_ELF_BAD_ENTRY;

    uint8_t *image = calloc(SPU_LS_SIZE,1);
    if (!image) return SPU_ELF_ALLOC;
    for (unsigned i=0;i<count;i++) {
        const Segment r = segments[i];
        if (r.filesz) memcpy(image+r.start,p+r.offset,r.filesz);
    }
    image[STACK_FRAME+1] = (uint8_t)(STACK_CHAIN >> 16);
    image[STACK_FRAME+2] = (uint8_t)(STACK_CHAIN >> 8);
    image[STACK_FRAME+3] = (uint8_t)STACK_CHAIN;
    spu_reset(s);
    memcpy(s->ls,image,SPU_LS_SIZE);
    free(image);
    s->pc = entry;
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
