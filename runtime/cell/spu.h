#ifndef HOMEBREW_CELL_SPU_H
#define HOMEBREW_CELL_SPU_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SPU_LS_SIZE = 256 * 1024, SPU_IN_CAPACITY = 4 };
typedef enum {
    SPU_CONTINUE, SPU_STOPPED, SPU_WAIT_INPUT, SPU_WAIT_OUTPUT,
    SPU_BAD_OPCODE, SPU_BAD_CHANNEL, SPU_BAD_PC, SPU_BUDGET
} SpuResult;

typedef struct {
    uint8_t ls[SPU_LS_SIZE];
    /* Each register has four architectural words, most significant first. */
    uint32_t reg[128][4];
    uint32_t pc, in[SPU_IN_CAPACITY], out;
    unsigned in_head, in_used;
    uint16_t stop_code;
    bool out_full, stopped;
} Spu;

/* One cooperative owner; no internal threads or locks. Use heap/static storage. */
void spu_reset(Spu *s);
bool spu_load(Spu *s, uint32_t ls_address, const void *bytes, size_t length);
bool spu_send(Spu *s, uint32_t word); /* host -> guest */
bool spu_receive(Spu *s, uint32_t *word); /* guest -> host */
SpuResult spu_step(Spu *s);
SpuResult spu_run(Spu *s, uint32_t max_instructions);
#endif
