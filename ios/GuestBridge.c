#include "GuestBridge.h"
#include "RSXClear.h"
#include "ppu_lv2.h"
#include <math.h>
#ifdef HB_TEST_SPU
#include "hb_spu_job.h"
#endif

enum { HB_FIFO_MAX = 32 };
typedef struct {
    uint32_t input;
    CellFs *files;
    HbPadService *pad;
    const HbPadSample *pad_sample;
    HbAudioService *audio;
    HBRSXQueue *queue;
    HBGuestEffects pending;
#ifdef HB_TEST_SPU
    bool spu_used;
#endif
} HBTick;

static unsigned quantize(float v) {
    if (!isfinite(v) || v<=0) return 0;
    if (v>=1) return 255;
    return (unsigned)(255.0f*v+0.5f);
}
uint32_t hb_guest_input(float x, float y, bool activated) {
    return quantize(x)|(quantize(y)<<8)|(activated ? UINT32_C(0x01000000) : 0);
}

static uint8_t pad_axis(float v){
    return isfinite(v) ? (uint8_t)quantize((v+1.0f)*0.5f) : 128;
}
HbPadSample hb_guest_gamepad(uint8_t d1,uint8_t d2,float lx,float ly,float rx,float ry){
    return (HbPadSample){.digital1=d1,.digital2=d2,.right_x=pad_axis(rx),.right_y=pad_axis(-ry),
                         .left_x=pad_axis(lx),.left_y=pad_axis(-ly)};
}

static bool consume(HBTick *tick,PpuState *s){
    uint64_t put;
    if(ppu_read(s,tick->queue->ctrl,4,&put)!=PPU_OK)return false;
    if(put==tick->queue->get){
        uint64_t get;
        return ppu_read(s,(uint64_t)tick->queue->ctrl+4,4,&get)==PPU_OK && get==put;
    }
    HBQueueFrame frame;
    if(tick->pending.has_scene || tick->pending.has_clear || !hb_rsx_queue_drain(tick->queue,s,&frame))return false;
    tick->pending.has_scene=frame.has_scene;tick->pending.scene=frame.scene;
    tick->pending.has_clear=frame.has_clear;tick->pending.argb=frame.argb;
    return true;
}

static int bridge_dispatch(PpuState *s, void *context) {
    HBTick *tick=context;
    switch (s->r[11]) {
        case HB_CA_INIT: case HB_CA_QUIT: case HB_CA_OPEN: case HB_CA_START:
        case HB_CA_STOP: case HB_CA_CLOSE: case HB_CA_ADD:
            return hb_audio_call(s,tick->audio,&tick->pending.pcm);
        case HB_IO_PAD_INIT: case HB_IO_PAD_READ: case HB_IO_PAD_END: case HB_IO_PAD_INFO2:
            return hb_ppu_pad_call(s,tick->pad,tick->pad_sample);
        case HB_SC_QUEUE_BIND:
            if(!hb_rsx_queue_bind(tick->queue,s,s->r[3],s->r[4],s->r[5],s->r[6]))return PPU_SYSCALL;
            s->r[3]=0; return PPU_OK;
        case HB_GCM_CONFIG: case HB_GCM_DISPLAY: case HB_GCM_ACTIVE: case HB_GCM_FLIP:
        case HB_GCM_FLIP_STATUS: case HB_GCM_RESET_FLIP_STATUS:
            /* A flip snapshots local pixels only after its queue is quiet.
             * Main-drawable overlay effects cannot be mixed with scanout. */
            if(s->r[11]==HB_GCM_FLIP && (tick->pending.has_scene || tick->pending.has_clear))return PPU_SYSCALL;
            return hb_display_call(tick->queue,s,&tick->pending.scanout);
        case HB_GCM_INIT: case HB_GCM_CONTROL: case HB_GCM_TO_OFFSET:
            /* A public getter is a cooperative GPU polling point. */
            if(s->r[11]==HB_GCM_CONTROL && tick->queue->gcm && !consume(tick,s))return PPU_SYSCALL;
            return hb_gcm_call(tick->queue,s);
        case HB_SC_PRESENT:
            if(tick->queue->bound && !consume(tick,s))return PPU_SYSCALL;
            return PPU_YIELD;
#ifdef HB_TEST_SPU
        case HB_SC_SPU_JOB:
            if(tick->spu_used){s->r[3]=HB_SPU_JOB_ARGS;return PPU_OK;}
            tick->spu_used=true;
            s->r[3]=hb_spu_job(s,s->r[3],s->r[4],s->r[5]);return PPU_OK;
#endif
        case HB_SC_INPUT:
            s->r[3]=tick->input;
            return PPU_OK;
        case HB_SC_CLEAR: {
            const uint64_t addr=s->r[3], len=s->r[4];
            uint8_t fifo[HB_FIFO_MAX];
            if ((addr&3) || !len || len>sizeof fifo || (len&3) ||
                addr>UINT32_MAX || addr+len>UINT64_C(0x100000000)) return PPU_SYSCALL;
            for (size_t i=0;i<len;i++) {
                uint64_t byte;
                if (ppu_read(s,addr+i,1,&byte)!=PPU_OK) return PPU_SYSCALL;
                fifo[i]=(uint8_t)byte;
            }
            if (!hb_rsx_clear(fifo,(size_t)len,&tick->pending.argb)) return PPU_SYSCALL;
            tick->pending.has_clear=true;
            s->r[3]=0;
            return PPU_OK;
        }
        case HB_SC_TONE:
            tick->pending.wants_tone=true; /* Coalesce a burst to one cue per tick. */
            s->r[3]=0;
            return PPU_OK;
        case HB_SC_MENU:
            if (s->r[3]>1 || s->r[4]>1) return PPU_SYSCALL;
            tick->pending.has_menu=true;
            tick->pending.menu_row=(uint8_t)s->r[3];
            tick->pending.menu_activated=s->r[4]!=0;
            s->r[3]=0;
            return PPU_OK;
        case HB_SC_SCENE: case HB_SC_RSX_FIFO: {
            const bool fifo=s->r[11]==HB_SC_RSX_FIFO;
            const uint64_t addr=s->r[3],len=s->r[4];
            uint8_t bytes[HB_RSX_DRAW_MAX];
            if((addr&3) || len<12 || len>sizeof bytes || addr>UINT32_MAX ||
               addr+len>UINT64_C(0x100000000))return PPU_SYSCALL;
            for(size_t i=0;i<len;i++){
                uint64_t one;
                if(ppu_read(s,addr+i,1,&one)!=PPU_OK)return PPU_SYSCALL;
                bytes[i]=(uint8_t)one;
            }
            if(!(fifo ? hb_rsx_immediate(bytes,(size_t)len,&tick->pending.scene) :
                         hb_scene_decode(bytes,(size_t)len,&tick->pending.scene)))return PPU_SYSCALL;
            tick->pending.has_scene=true;
            s->r[3]=0;
            return PPU_OK;
        }
        default:
            return ppu_lv2_dispatch(s,tick->files);
    }
}

int hb_machine_frame_with_pad(HBGuestMachine *m,uint64_t budget,uint32_t input,
                              const HbPadSample *sample,uint64_t *result,HBGuestEffects *effects) {
    if(!m) return PPU_STATE;
    if(m->failure) return m->failure;
    if(!m->guest.opened) {
        int opened=ppu_session_open(&m->guest);
        if(opened) { m->failure=opened; return opened; }
    }
    hb_ppu_pad_snapshot(&m->pad,sample);
    HBTick tick={.input=input&UINT32_C(0x0100ffff),.files=&m->files,.pad=&m->pad,.pad_sample=sample,
                 .audio=&m->audio,.queue=&m->queue};
    uint64_t value;
    int rc=ppu_session_step(&m->guest,budget,&value,bridge_dispatch,&tick);
    if(rc==PPU_OK && m->queue.gcm && !consume(&tick,&m->guest.cpu))rc=PPU_SYSCALL;
    if(!cell_fs_finish_step(&m->files,rc==PPU_OK || rc==PPU_YIELD))rc=PPU_STATE;
    if(rc!=PPU_YIELD) { ppu_session_close(&m->guest); cell_fs_close_all(&m->files); m->pad=(HbPadService){0}; m->audio=(HbAudioService){0}; m->queue=(HBRSXQueue){0}; }
    if(rc!=PPU_OK && rc!=PPU_YIELD) { m->failure=rc; return rc; }
    if(result) *result=value;
    if(effects) *effects=tick.pending;
    return PPU_OK;
}
int hb_machine_frame(HBGuestMachine *m,uint64_t budget,uint32_t input,uint64_t *result,HBGuestEffects *effects) {
    /* Existing touch/diagnostic profile: one always present virtual pad. */
    const HbPadSample sample={.digital2=(input&UINT32_C(0x01000000))?0x40:0,.right_x=128,.right_y=128,
                              .left_x=(uint8_t)input,.left_y=(uint8_t)(input>>8)};
    return hb_machine_frame_with_pad(m,budget,input,&sample,result,effects);
}
void hb_machine_reset(HBGuestMachine *m) {
    if(m) { ppu_session_close(&m->guest); cell_fs_close_all(&m->files); m->pad=(HbPadService){0}; m->audio=(HbAudioService){0}; m->queue=(HBRSXQueue){0}; m->failure=0; }
}
int hb_guest_tick(uint64_t budget, uint32_t input, uint64_t *result, HBGuestEffects *effects) {
    HBGuestMachine machine={0};
    int rc=hb_machine_frame(&machine,budget,input,result,effects);
    hb_machine_reset(&machine);
    return rc;
}
