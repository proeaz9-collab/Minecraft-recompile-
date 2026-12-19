#ifndef HB_SPU_ELF_LAYOUT_H
#define HB_SPU_ELF_LAYOUT_H
#include "spu_elf.h"
#include <string.h>

/* Inspect plain SPU ELF independently of allocating or executing an SPU. */
enum {
    ELF_HEADER = 52, PROGRAM_HEADER = 32, MAX_HEADERS = 64,
    STACK_FRAME = SPU_LS_SIZE - 48, STACK_CHAIN = SPU_LS_SIZE - 16,
    PT_NULL = 0, PT_LOAD = 1, PT_NOTE = 4, PF_X = 1
};
typedef struct {uint32_t offset,start,filesz,memsz;} SpuElfSegment;
typedef struct {
    uint32_t entry;
    unsigned count, public_segments,notes;
    SpuElfSegment segments[MAX_HEADERS];
} SpuElfLayout;
static inline uint32_t be16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }
static inline uint32_t be32(const uint8_t *p) {
    return (be16(p) << 16) | be16(p + 2);
}
static inline SpuElfResult spu_elf_inspect(const void *bytes,size_t n,SpuElfLayout *out) {
    const uint8_t *p = bytes;
    if (!out || !p || n < ELF_HEADER || memcmp(p, "\x7f" "ELF", 4) ||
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

    SpuElfLayout layout={.entry=entry};
    bool executable_entry = false;
    for (unsigned i=0;i<phnum;i++) {
        const uint8_t *ph = p + phoff + i*PROGRAM_HEADER;
        const uint32_t type = be32(ph);
        if (type == PT_NULL) continue;
        if (type == PT_NOTE) { layout.notes++;continue; }
        if (type != PT_LOAD) return SPU_ELF_UNSUPPORTED;

        const SpuElfSegment r = {be32(ph+4),be32(ph+8),be32(ph+16),be32(ph+20)};
        const uint32_t flags = be32(ph+24), align = be32(ph+28);
        if (flags & ~7u) return SPU_ELF_UNSUPPORTED;
        if ((align > 1 && ((align & (align-1)) || ((r.start ^ r.offset) & (align-1)))) ||
            r.offset > n || r.filesz > n-r.offset || r.filesz > r.memsz ||
            r.start > STACK_FRAME || r.memsz > STACK_FRAME-r.start)
            return SPU_ELF_BAD_SEGMENT;
        if (!r.memsz) continue;
        for (unsigned j=0;j<layout.count;j++) {
            const SpuElfSegment a = layout.segments[j];
            if (r.start < a.start + a.memsz && a.start < r.start + r.memsz)
                return SPU_ELF_BAD_SEGMENT;
        }
        if ((flags & PF_X) && entry >= r.start && r.filesz >= 4 &&
            entry-r.start <= r.filesz-4) executable_entry = true;
        layout.segments[layout.count++] = r;
        layout.public_segments+=(r.filesz!=0)+(r.memsz!=r.filesz);
    }
    if (!executable_entry) return SPU_ELF_BAD_ENTRY;

    *out=layout;return SPU_ELF_OK;
}
#endif
