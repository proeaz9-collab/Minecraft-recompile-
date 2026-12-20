#include "ppu.h"
#include <stdlib.h>
#include <string.h>
enum { PPE_CACHE_BLOCK=128 };
int ppu_map(PpuState *s,uint32_t base,uint32_t size,unsigned flags,const uint8_t *data,size_t n) {
  uint64_t end=(uint64_t)base+size;
  if(!s||!size||end>UINT64_C(0x100000000)||n>size||(n&&!data)||s->count>=PPU_SEG_MAX||
     (flags & ~7u)||((flags & (PPU_W|PPU_X))==(PPU_W|PPU_X))) return PPU_MEMORY;
  for(unsigned i=0;i<s->count;i++){
    PpuRegion r=s->regions[i];
    if(base<(uint64_t)r.base+r.size && r.base<end) return PPU_MEMORY;
  }
  uint8_t *p=calloc(size,1);
  if(!p) return PPU_ALLOC;
  if(n) memcpy(p,data,n);
  s->regions[s->count++]=(PpuRegion){base,size,flags,p,0};
  return PPU_OK;
}
void ppu_drop(PpuState *s){
  if(s){
    s->reservation_width=0;while(s->count)free(s->regions[--s->count].bytes);
    for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)free(s->spu_groups.slots[i].execution);
    for(unsigned i=0;i<PPU_SPU_IMAGES_MAX;i++)free(s->spu_groups.images[i].elf);
    s->spu_groups=(PpuSpuGroups){0};
  }
}
static uint8_t *locate_range(PpuState *s,uint64_t ea,size_t n,unsigned access) {
  if(!s||!n||ea>UINT32_MAX||n>UINT64_C(0x100000000)-ea) return NULL;
  for(unsigned i=0;i<s->count;i++) {
    PpuRegion *r=&s->regions[i];
    if((r->flags & access)==access && ea>=r->base && ea+n<=(uint64_t)r->base+r->size)
      return r->bytes+(size_t)(ea-r->base);
  }
  return NULL;
}
static uint8_t *locate(PpuState *s,uint64_t ea,unsigned n,unsigned access) {
  if(n!=1&&n!=2&&n!=4&&n!=8)return NULL;
  return locate_range(s,ea,n,access);
}
static uint32_t load_be32(const uint8_t *p) {
  return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}
int ppu_read(PpuState *s,uint64_t ea,unsigned n,uint64_t *out) {
  const uint8_t *p=locate(s,ea,n,PPU_R); if(!p||!out)return PPU_MEMORY;
  /* Fixed widths let host compilers fold the big-endian byte loads into a
   * native load + byte reverse. Byte access also permits unaligned guests. */
  switch(n){
    case 1:*out=p[0];break;
    case 2:*out=(uint32_t)p[0]<<8 | p[1];break;
    case 4:*out=load_be32(p);break;
    case 8:*out=(uint64_t)load_be32(p)<<32 | load_be32(p+4);break;
    default:return PPU_MEMORY;
  }
  return PPU_OK;
}
int ppu_load_bytes(PpuState *s,uint64_t address,void *dst,size_t n) {
  const uint8_t *p=locate_range(s,address,n,PPU_R);
  if(!p||!dst)return PPU_MEMORY;
  memcpy(dst,p,n);
  return PPU_OK;
}
int ppu_store_bytes(PpuState *s,uint64_t address,const void *src,size_t n) {
  uint8_t *p=locate_range(s,address,n,PPU_W);
  if(!p||!src)return PPU_MEMORY;
  ppu_invalidate_reservation(s,address,n);
  memcpy(p,src,n);
  return PPU_OK;
}
int ppu_vmx_load(PpuState *s,uint64_t address,unsigned reg) {
  if(reg>=32)return PPU_BAD_PC;
  const uint8_t *p=locate_range(s,address&~UINT64_C(15),16,PPU_R);
  if(!p)return PPU_MEMORY;
  memcpy(s->v[reg],p,16);
  return PPU_OK;
}
int ppu_vmx_store(PpuState *s,uint64_t address,unsigned reg) {
  if(!s)return PPU_MEMORY;
  if(reg>=32)return PPU_BAD_PC;
  return ppu_store_bytes(s,address&~UINT64_C(15),s->v[reg],16);
}
int ppu_zero_cache_block(PpuState *s,uint64_t address) {
  static const uint8_t zeros[PPE_CACHE_BLOCK]={0};
  const uint64_t base=address & ~(uint64_t)(PPE_CACHE_BLOCK-1);
  return ppu_store_bytes(s,base,zeros,sizeof zeros);
}
int ppu_writable(PpuState *s,uint64_t ea,unsigned n) {
  return locate(s,ea,n,PPU_W)!=NULL;
}
int ppu_write(PpuState *s,uint64_t ea,unsigned n,uint64_t v) {
  uint8_t *p=locate(s,ea,n,PPU_W); if(!p)return PPU_MEMORY;
  ppu_invalidate_reservation(s,ea,n);
  for(unsigned i=n;i;i--){p[i-1]=(uint8_t)v;v>>=8;}
  return PPU_OK;
}

void ppu_invalidate_reservation(PpuState *s,uint64_t address,size_t size) {
  if(!s||!s->reservation_width||!size)return;
  const uint64_t base=(uint64_t)(s->reservation_address & ~(uint32_t)(PPE_CACHE_BLOCK-1));
  if(address<base+PPE_CACHE_BLOCK && (address>=base || size>base-address))
    s->reservation_width=0;
}
int ppu_load_reserve(PpuState *s,uint64_t address,unsigned width,uint64_t *value) {
  if(!s)return PPU_MEMORY;
  s->reservation_width=0;
  if((width!=4&&width!=8)||(address&(width-1))||ppu_read(s,address,width,value))
    return PPU_MEMORY;
  s->reservation_address=(uint32_t)address;
  s->reservation_width=width;
  return PPU_OK;
}
int ppu_store_conditional(PpuState *s,uint64_t address,unsigned width,uint64_t value) {
  if(!s)return PPU_MEMORY;
  const int match=s->reservation_width==width && s->reservation_address==address;
  s->reservation_width=0;
  if((width!=4&&width!=8)||(address&(width-1))||!locate(s,address,width,PPU_W))
    return PPU_MEMORY;
  if(match && ppu_write(s,address,width,value)!=PPU_OK)return PPU_MEMORY;
  uint32_t cr0=(match?2u:0u)|(uint32_t)((s->xer>>31)&1u);
  s->cr=(s->cr&UINT32_C(0x0fffffff))|(cr0<<28);
  return PPU_OK;
}

void ppu_session_close(PpuSession *session) {
  if(session) {
    ppu_drop(&session->cpu);
    *session=(PpuSession){0};
  }
}
