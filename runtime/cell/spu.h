#ifndef HOMEBREW_CELL_SPU_H
#define HOMEBREW_CELL_SPU_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SPU_LS_SIZE = 256 * 1024, SPU_IN_CAPACITY = 4 };
typedef enum {
    SPU_CONTINUE, SPU_STOPPED, SPU_WAIT_INPUT, SPU_WAIT_OUTPUT,
    SPU_BAD_OPCODE, SPU_BAD_CHANNEL, SPU_BAD_PC, SPU_BUDGET,
    SPU_BAD_DMA, SPU_UNSUPPORTED_DMA, SPU_WAIT_TAG, SPU_WAIT_EVENT
} SpuResult;

/* Resolve an entire mapped (readable for GET, writable for PUT) span.
 * Return NULL without modifying guest memory on denial. The pointer is used
 * only during the current SPU instruction. Decode never treats an EA as a
 * pointer. Binding and map lifetime are owned by the single-threaded host. */
typedef uint8_t *(*SpuDmaResolve)(void *context, uint64_t ea, size_t size, bool put);
typedef struct { uint64_t ea; const uint8_t *bytes; size_t size; } SpuDmaWrite;
/* Optional host transaction: resolve every entire destination before modifying
 * any bytes or reservations, then copy in order. False leaves all destinations
 * unchanged. Source pointers are valid only for the duration of the call. */
typedef bool (*SpuDmaWriteList)(void *context,const SpuDmaWrite *writes,size_t count);
typedef struct {
    SpuDmaResolve resolve;
    SpuDmaWriteList write_list;
    void *context;
    uint32_t lsa, eah, eal, size, tag, mask, tag_status;
    bool wait_any, tag_ready;
} SpuMfc;

typedef struct {
    uint8_t ls[SPU_LS_SIZE];
    /* Each register has four architectural words, most significant first. */
    uint32_t reg[128][4];
    uint32_t pc, in[SPU_IN_CAPACITY], out;
    uint32_t events_pending, event_mask;
    unsigned in_head, in_used;
    uint16_t stop_code;
    bool out_full, stopped, event_ready;
    SpuMfc mfc;
} Spu;

/* One cooperative owner; no internal threads or locks. Use heap/static storage. */
void spu_reset(Spu *s); /* clears the DMA binding */
void spu_attach_dma(Spu *s, SpuDmaResolve resolve, void *context);
void spu_attach_dma_with_list(Spu *s, SpuDmaResolve resolve, SpuDmaWriteList write_list, void *context);
bool spu_load(Spu *s, uint32_t ls_address, const void *bytes, size_t length);
bool spu_send(Spu *s, uint32_t word); /* host -> guest */
bool spu_receive(Spu *s, uint32_t *word); /* guest -> host */
SpuResult spu_step(Spu *s);
SpuResult spu_run(Spu *s, uint32_t max_instructions);
#endif
