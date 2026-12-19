#include "spu_elf.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

enum { MAX_INPUT = 4 * 1024 * 1024, DEFAULT_BUDGET = 1000000 };
static bool parse_u32(const char *arg, uint32_t *value) {
    char *end;
    if (arg[0] < '0' || arg[0] > '9') return false;
    errno = 0;
    unsigned long long v = strtoull(arg,&end,0);
    if (errno || arg == end || *end || v>UINT32_MAX) return false;
    *value = (uint32_t)v;
    return true;
}
static void drain(Spu *s) {
    uint32_t value;
    if (spu_receive(s,&value)) printf("mailbox: 0x%08" PRIx32 "\n",value);
}
static const char *reason(SpuResult r) {
    switch (r) {
        case SPU_WAIT_INPUT: return "guest is waiting for an inbound mailbox word";
        case SPU_WAIT_TAG: return "no MFC tag status is ready";
        case SPU_WAIT_EVENT: return "guest is waiting for an SPU event";
        case SPU_WAIT_LIST: return "no MFC list-stall status is ready";
        case SPU_BAD_OPCODE: return "unsupported SPU instruction";
        case SPU_BAD_CHANNEL: return "unsupported SPU channel";
        case SPU_BAD_PC: return "invalid SPU instruction address";
        case SPU_BAD_DMA: return "invalid DMA; this runner does not attach a PPU memory map";
        case SPU_UNSUPPORTED_DMA: return "unsupported DMA command";
        default: return "unexpected SPU status";
    }
}
int main(int argc, char **argv) {
    if (argc < 2 || argc > 7) {
        fputs("usage: spu-run FILE.elf [instruction-budget [mailbox-word ...]]\n",stderr);
        return 2;
    }
    uint32_t budget = DEFAULT_BUDGET, inputs[SPU_IN_CAPACITY];
    if (argc > 2 && (!parse_u32(argv[2],&budget) || !budget)) {
        fputs("instruction budget must be a positive 32-bit number\n",stderr);
        return 2;
    }
    for (int i=3;i<argc;i++) if (!parse_u32(argv[i],&inputs[i-3])) {
        fputs("mailbox words must be unsigned 32-bit numbers\n",stderr);
        return 2;
    }
    FILE *f = fopen(argv[1],"rb");
    if (!f) { perror("spu-run"); return 1; }
    uint8_t *bytes = malloc(MAX_INPUT + 1u);
    Spu *s = malloc(sizeof *s);
    if (!bytes || !s) {
        fputs("out of memory\n",stderr); fclose(f); free(bytes); free(s); return 1;
    }
    size_t n = fread(bytes,1,MAX_INPUT+1u,f);
    bool invalid = ferror(f) || n > MAX_INPUT;
    fclose(f);
    if (invalid) {
        fputs("file read failed or exceeds 4 MiB\n",stderr); free(bytes); free(s); return 1;
    }
    SpuElfResult loaded = spu_load_elf(s,bytes,n);
    free(bytes);
    if (loaded != SPU_ELF_OK) {
        fprintf(stderr,"%s\n",spu_elf_error(loaded)); free(s); return 1;
    }
    for (int i=3;i<argc;i++) (void)spu_send(s,inputs[i-3]);
    while (budget) {
        SpuResult result = spu_step(s);
        drain(s);
        if (result == SPU_STOPPED) {
            printf("stopped: 0x%04x\n",(unsigned)s->stop_code); free(s); return 0;
        }
        if (result == SPU_WAIT_OUTPUT) continue; /* drain removed pending word; retry */
        if (result != SPU_CONTINUE) {
            fprintf(stderr,"SPU at 0x%05" PRIx32 ": %s\n",s->pc,reason(result)); free(s); return 1;
        }
        budget--;
    }
    fprintf(stderr,"SPU at 0x%05" PRIx32 ": instruction budget exhausted\n",s->pc);
    free(s);
    return 1;
}
