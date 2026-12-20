#ifndef PS3_HOMEBREW_PPU_H
#define PS3_HOMEBREW_PPU_H
#include <stdint.h>
#include <stddef.h>
#include "cell/spu_groups.h"
enum { PPU_OK=0, PPU_BUDGET=1, PPU_BAD_PC=2, PPU_MEMORY=3, PPU_ALLOC=4, PPU_SYSCALL=5, PPU_YIELD=6, PPU_STATE=7, PPU_FP_FORMAT=8 };
enum { PPU_X=1, PPU_W=2, PPU_R=4, PPU_SEG_MAX=64 };
typedef struct { uint32_t base, size; unsigned flags; uint8_t *bytes; unsigned lv2_heap; } PpuRegion;
typedef struct {
  uint64_t r[32], f[32], lr, ctr, pc, xer;
  uint8_t v[32][16]; /* Big-endian architectural byte order, not host SIMD order. */
  uint32_t vscr, cr, reservation_address; unsigned reservation_width, count; PpuRegion regions[PPU_SEG_MAX];
  PpuSpuGroups spu_groups;
} PpuState;
int ppu_map(PpuState *s,uint32_t base,uint32_t size,unsigned flags,const uint8_t *data,size_t n);
void ppu_drop(PpuState *s);
int ppu_read(PpuState *s,uint64_t address,unsigned width,uint64_t *value);
int ppu_load_bytes(PpuState *s,uint64_t address,void *dst,size_t n);
int ppu_store_bytes(PpuState *s,uint64_t address,const void *src,size_t n);
int ppu_vmx_load(PpuState *s,uint64_t address,unsigned reg);
int ppu_vmx_store(PpuState *s,uint64_t address,unsigned reg);
/* Cacheable PPE memory only: zero the containing 128-byte block. */
int ppu_zero_cache_block(PpuState *s,uint64_t address);
int ppu_writable(PpuState *s,uint64_t address,unsigned width);
int ppu_write(PpuState *s,uint64_t address,unsigned width,uint64_t value);
/* Cooperative, single-PPE reservation profile; not a multithreaded mutex. */
int ppu_load_reserve(PpuState *s,uint64_t address,unsigned width,uint64_t *value);
int ppu_store_conditional(PpuState *s,uint64_t address,unsigned width,uint64_t value);
void ppu_invalidate_reservation(PpuState *s,uint64_t address,size_t size);
typedef int (*PpuSyscall)(PpuState *state,void *context);
/* Caller initializes with {0}; do not copy a live session. One owner, no
 * concurrent entry. Budget expiration resumes at the next unpaid instruction;
 * a syscall returning PPU_YIELD commits that syscall exactly once on resume.
 * All other exits (including normal return) are sticky until close/reopen. */
typedef struct { PpuState cpu; int opened,terminal,status; } PpuSession;
int ppu_session_open(PpuSession *session);
int ppu_session_step(PpuSession *session,uint64_t budget,uint64_t *result,PpuSyscall syscall,void *context);
void ppu_session_close(PpuSession *session);
int ppu_guest_run(uint64_t budget,uint64_t *result,PpuSyscall syscall,void *context);
int ppu_demo_run(uint64_t budget,uint64_t *result);
#endif
