#ifndef HOMEBREW_CELL_SPU_H
#define HOMEBREW_CELL_SPU_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SPU_LS_SIZE = 256 * 1024, SPU_IN_CAPACITY = 4, SPU_DMA_LIST_BYTES = 16 * 1024 };
typedef enum {
    SPU_CONTINUE, SPU_STOPPED, SPU_WAIT_INPUT, SPU_WAIT_OUTPUT,
    SPU_BAD_OPCODE, SPU_BAD_CHANNEL, SPU_BAD_PC, SPU_BUDGET,
    SPU_BAD_DMA, SPU_UNSUPPORTED_DMA, SPU_WAIT_TAG, SPU_WAIT_EVENT, SPU_WAIT_LIST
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
    uint32_t begin, at, end, cursor, eah, tag;
    bool active, put;
} SpuDmaList;
typedef struct {
    SpuDmaResolve resolve;
    SpuDmaWriteList write_list;
    void *context;
    uint32_t lsa, eah, eal, size, tag, mask, tag_status, list_notify;
    bool wait_any, wait_all, tag_ready, allow_read_resume, allow_write_resume;
    SpuDmaList list;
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
/* Opt in only when a worker may be discarded on a fault after a visible local
 * list element. Set staged_put only with a write-list callback whose writes
 * remain private to a host group transaction until all workers succeed. */
void spu_enable_cooperative_list_resume(Spu *s,bool staged_put);
bool spu_has_pending_dma(const Spu *s);
bool spu_load(Spu *s, uint32_t ls_address, const void *bytes, size_t length);
bool spu_send(Spu *s, uint32_t word); /* host -> guest */
bool spu_receive(Spu *s, uint32_t *word); /* guest -> host */
SpuResult spu_step(Spu *s);
SpuResult spu_run(Spu *s, uint32_t max_instructions);
#endif
