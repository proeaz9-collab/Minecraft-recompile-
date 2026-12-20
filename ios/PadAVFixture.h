#ifndef HB_PAD_AV_FIXTURE_H
#define HB_PAD_AV_FIXTURE_H
#include "GuestBridge.h"

enum { HB_PAD_AV_FRAMES=10, HB_PAD_AV_EXIT_STEP=11,
       HB_PAD_AV_FRAME_BYTES=1+4*HB_SCAN_W*HB_SCAN_H,
       HB_PAD_AV_PACKET_BYTES=HB_PAD_AV_FRAME_BYTES+8*HB_AUDIO_FRAMES };

/* Deterministic test injection, shared by the Linux collector and the
 * explicitly enabled Simulator test. Not used for physical input. */
static inline bool hb_pad_av_input(unsigned step,HbPadSample *sample){
    if(step==1 || step==7 || step<1 || step>HB_PAD_AV_EXIT_STEP)return false;
    const uint8_t buttons=step==11 ? 0xc0 : (step==3 || step==4 || step==6 || step==8 || step==10) ? 0x40 : 0;
    const float x=step==3 || step==4 ? -.75f : (step==5 || step==6 || step==10) ? .75f : 0;
    *sample=hb_guest_gamepad(0,buttons,x,0,0,0);
    return true;
}
static inline void hb_pad_av_be32(uint8_t *out,uint32_t value){
    out[0]=(uint8_t)(value>>24);out[1]=(uint8_t)(value>>16);
    out[2]=(uint8_t)(value>>8);out[3]=(uint8_t)value;
}
/* This packet is evidence from successful native guest effects, not a
 * microphone recording. Float words are clipped at the playback boundary. */
static inline size_t hb_pad_av_packet(const HBGuestEffects *e,uint8_t *out,size_t capacity){
    if(!e || !out || !e->scanout.valid || e->scanout.id!=4 ||
       e->has_menu || e->has_clear || e->has_scene || e->wants_tone || e->pcm.contributions>1)return 0;
    const bool has_pcm=e->pcm.contributions!=0;
    const size_t bytes=has_pcm ? HB_PAD_AV_PACKET_BYTES : HB_PAD_AV_FRAME_BYTES;
    if(capacity<bytes)return 0;
    out[0]=has_pcm;
    for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++)hb_pad_av_be32(out+1+4*i,e->scanout.argb[i]);
    if(has_pcm){
        float left[HB_AUDIO_FRAMES],right[HB_AUDIO_FRAMES];
        if(!hb_audio_planar(&e->pcm,left,right,HB_AUDIO_FRAMES))return 0;
        for(unsigned n=0;n<HB_AUDIO_FRAMES;n++){
            uint32_t l,r;
            memcpy(&l,&left[n],4);memcpy(&r,&right[n],4);
            hb_pad_av_be32(out+HB_PAD_AV_FRAME_BYTES+8*n,l);
            hb_pad_av_be32(out+HB_PAD_AV_FRAME_BYTES+8*n+4,r);
        }
    }
    return bytes;
}
#endif
