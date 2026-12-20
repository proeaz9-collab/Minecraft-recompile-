#include "GuestBridge.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* Capture actual bridge effects; pixel and waveform expectations are in
 * the independent offline checker, not in this collector. */
static void be32(FILE *f,uint32_t word){
    for(unsigned i=0;i<4;i++)assert(fputc((word>>(24-8*i))&255,f)!=EOF);
}
static void pcm32(FILE *f,float sample){
    uint32_t word;
    memcpy(&word,&sample,sizeof word);
    be32(f,word);
}

int main(int argc,char **argv){
    assert(argc==2);
    const HbPadSample idle=hb_guest_gamepad(0,0,0,0,0,0);
    const HbPadSample left=hb_guest_gamepad(0,0x40,-.75f,0,0,0);
    const HbPadSample right_up=hb_guest_gamepad(0,0,.75f,0,0,0);
    const HbPadSample right_down=hb_guest_gamepad(0,0x40,.75f,0,0,0);
    const HbPadSample center_down=hb_guest_gamepad(0,0x40,0,0,0,0);
    const HbPadSample close=hb_guest_gamepad(0,0xc0,0,0,0,0);
    const HbPadSample *stages[]={NULL,&idle,&left,&left,&right_up,&right_down,
                                 NULL,&center_down,&idle,&right_down};
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t value=0;
    FILE *f=fopen(argv[1],"wb");assert(f);
    for(unsigned i=0;i<sizeof stages/sizeof *stages;i++){
        int rc=hb_machine_frame_with_pad(&m,15000,0,stages[i],&value,&e);
        if(rc || value || !e.scanout.valid)
            fprintf(stderr,"interactive A/V frame %u: rc=%d result=%" PRIu64 " scanout=%d\n",i,rc,value,e.scanout.valid);
        assert(rc==PPU_OK && !value && e.scanout.valid && e.scanout.id==4 && m.queue.flips==i+1);
        assert(m.guest.opened && m.audio.initialized && m.pad.connected==(stages[i]!=NULL));
        assert(!e.wants_tone && !e.has_clear && !e.has_scene && !e.has_menu);
        assert(e.pcm.contributions<=1);
        assert(fputc((int)e.pcm.contributions,f)!=EOF);
        for(unsigned p=0;p<HB_SCAN_W*HB_SCAN_H;p++)be32(f,e.scanout.argb[p]);
        if(e.pcm.contributions){
            float left_ch[HB_AUDIO_FRAMES],right_ch[HB_AUDIO_FRAMES];
            assert(hb_audio_planar(&e.pcm,left_ch,right_ch,HB_AUDIO_FRAMES));
            for(unsigned n=0;n<HB_AUDIO_FRAMES;n++){
                pcm32(f,left_ch[n]);
                pcm32(f,right_ch[n]);
            }
        }
    }
    assert(hb_machine_frame_with_pad(&m,15000,0,&close,&value,&e)==PPU_OK);
    assert(value==42 && !m.guest.opened && !m.audio.initialized && !m.pad.max_ports);
    assert(!e.scanout.valid && !e.pcm.contributions && !e.wants_tone);
    assert(fclose(f)==0);
    hb_machine_reset(&m);
}
