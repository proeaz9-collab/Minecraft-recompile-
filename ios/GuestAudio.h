#ifndef HB_GUEST_AUDIO_H
#define HB_GUEST_AUDIO_H
#include "ppu.h"
#include "ppu_fpu.h"
#include <float.h>
#include <stdbool.h>

_Static_assert(sizeof(float)==4 && FLT_RADIX==2 && FLT_MANT_DIG==24,
               "CellAudio PCM requires IEEE binary32");
enum { HB_AUDIO_RATE=48000, HB_AUDIO_FRAMES=256, HB_AUDIO_CHANNELS=2, HB_AUDIO_MAX_ADDS=4 };
/* Private AOT import traps. These aren't stock LV2 syscall numbers. */
enum { HB_CA_INIT=0x4c00, HB_CA_QUIT, HB_CA_OPEN, HB_CA_START, HB_CA_STOP, HB_CA_CLOSE, HB_CA_ADD };
#define HB_CA_ALREADY_INIT UINT32_C(0x80310701)
#define HB_CA_NOT_INIT     UINT32_C(0x80310703)
#define HB_CA_PARAM        UINT32_C(0x80310704)
#define HB_CA_PORT_FULL    UINT32_C(0x80310705)
#define HB_CA_ALREADY_RUN  UINT32_C(0x80310706)
#define HB_CA_NOT_OPEN     UINT32_C(0x80310707)
#define HB_CA_NOT_RUN      UINT32_C(0x80310708)
enum { HB_CA_CLOSED, HB_CA_OPENED, HB_CA_RUNNING };
typedef struct { bool initialized; unsigned state; float level; } HbAudioService;
typedef struct { unsigned contributions; float stereo[HB_AUDIO_FRAMES*HB_AUDIO_CHANNELS]; } HbAudioBlock;

static inline uint32_t hb_audio_open(PpuState *s,HbAudioService *service){
    const uint64_t param=s->r[3], out=s->r[4];
    uint64_t channels,blocks,attr,bits;
    if(!param || param>UINT32_MAX || (param&7) || !out || (out&3) ||
       ppu_read(s,param,8,&channels) || ppu_read(s,param+8,8,&blocks) ||
       ppu_read(s,param+16,8,&attr) || ppu_read(s,param+24,4,&bits) ||
       channels!=HB_AUDIO_CHANNELS || (blocks!=8 && blocks!=16 && blocks!=32) ||
       (attr!=0 && attr!=0x1000))return HB_CA_PARAM;
    const double level=attr ? ppu_f32((uint32_t)bits) : 1.0;
    if(!isfinite(level) || level<0 || level>1 || !ppu_writable(s,out,4))return HB_CA_PARAM;
    if(service->state!=HB_CA_CLOSED)return HB_CA_PORT_FULL;
    (void)ppu_write(s,out,4,0); /* The bounded homebrew profile owns one port. */
    service->state=HB_CA_OPENED;service->level=(float)level;
    return 0;
}

static inline bool hb_audio_readable(const PpuState *s,uint64_t at,size_t n){
    if(!at || (at&3) || at>UINT32_MAX || n>UINT64_C(0x100000000)-at)return false;
    for(unsigned i=0;i<s->count;i++){
        const PpuRegion *r=&s->regions[i];
        if((r->flags&PPU_R) && r->bytes && at>=r->base && at+n<=(uint64_t)r->base+r->size)return true;
    }
    return false;
}

static inline uint32_t hb_audio_add(PpuState *s,const HbAudioService *service,HbAudioBlock *block){
    const uint64_t at=s->r[4];
    const double gain=ppu_f64(s->f[1]); /* PPC64 passes the float volume in f1. */
    if(service->state!=HB_CA_RUNNING)return HB_CA_NOT_RUN;
    if(s->r[5]!=HB_AUDIO_FRAMES || !isfinite(gain) || gain< -16 || gain>16 ||
       !hb_audio_readable(s,at,sizeof block->stereo))return HB_CA_PARAM;
    if(block->contributions==HB_AUDIO_MAX_ADDS)return HB_CA_PORT_FULL;
    float input[HB_AUDIO_FRAMES*HB_AUDIO_CHANNELS];
    for(unsigned i=0;i<HB_AUDIO_FRAMES*HB_AUDIO_CHANNELS;i++){
        uint64_t bits;
        if(ppu_read(s,at+4u*i,4,&bits))return HB_CA_PARAM;
        const double sample=ppu_f32((uint32_t)bits);
        if(!isfinite(sample) || sample<-1 || sample>1)return HB_CA_PARAM;
        input[i]=(float)sample; /* Check the last sample before changing the mix. */
    }
    const float scale=(float)gain*service->level;
    for(unsigned i=0;i<HB_AUDIO_FRAMES*HB_AUDIO_CHANNELS;i++){
        const float weighted=input[i]*scale;
        block->stereo[i]+=weighted;
    }
    block->contributions++;
    return 0;
}

static inline int hb_audio_call(PpuState *s,HbAudioService *service,HbAudioBlock *block){
    uint32_t err=0;
    const uint64_t op=s->r[11];
    if(op<HB_CA_INIT || op>HB_CA_ADD)return PPU_SYSCALL;
    if(op==HB_CA_INIT){
        if(service->initialized)err=HB_CA_ALREADY_INIT;
        else *service=(HbAudioService){.initialized=true};
    }else if(!service->initialized){
        err=HB_CA_NOT_INIT;
    }else if(op==HB_CA_QUIT){
        *service=(HbAudioService){0};
    }else if(op==HB_CA_OPEN){
        err=hb_audio_open(s,service);
    }else if(s->r[3]!=0){
        err=HB_CA_PARAM;
    }else if(service->state==HB_CA_CLOSED){
        err=op==HB_CA_STOP ? HB_CA_NOT_RUN : HB_CA_NOT_OPEN;
    }else switch(op){
        case HB_CA_START:
            if(service->state==HB_CA_RUNNING)err=HB_CA_ALREADY_RUN;
            else service->state=HB_CA_RUNNING;
            break;
        case HB_CA_STOP:
            if(service->state!=HB_CA_RUNNING)err=HB_CA_NOT_RUN;
            else service->state=HB_CA_OPENED;
            break;
        case HB_CA_CLOSE:
            service->state=HB_CA_CLOSED;
            break;
        case HB_CA_ADD:
            err=hb_audio_add(s,service,block);
            break;
        default: return PPU_SYSCALL;
    }
    s->r[3]=err ? UINT64_C(0xffffffff00000000)|err : 0;
    return PPU_OK;
}

/* Exactly one planar 256-frame float block for AVAudioEngine. Clip only at
 * this output endpoint so additive inputs combine before saturation. */
static inline bool hb_audio_planar(const HbAudioBlock *b,float *left,float *right,unsigned capacity){
    if(!b || !b->contributions || !left || !right || capacity<HB_AUDIO_FRAMES)return false;
    for(unsigned i=0;i<HB_AUDIO_FRAMES;i++){
        const float l=b->stereo[2*i],r=b->stereo[2*i+1];
        left[i]=l<-1 ? -1 : l>1 ? 1 : l;
        right[i]=r<-1 ? -1 : r>1 ? 1 : r;
    }
    return true;
}
#endif
