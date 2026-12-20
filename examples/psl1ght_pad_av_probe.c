#include "PadAVFixture.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* Capture actual bridge effects; pixel and waveform expectations are in
 * the independent offline checker, not in this collector. */
int main(int argc,char **argv){
    assert(argc==2);
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t value=0;
    FILE *f=fopen(argv[1],"wb");assert(f);
    for(unsigned step=1;step<=HB_PAD_AV_FRAMES;step++){
        HbPadSample sample;
        const bool connected=hb_pad_av_input(step,&sample);
        int rc=hb_machine_frame_with_pad(&m,15000,0,connected?&sample:NULL,&value,&e);
        if(rc || value || !e.scanout.valid)
            fprintf(stderr,"interactive A/V frame %u: rc=%d result=%" PRIu64 " scanout=%d\n",step,rc,value,e.scanout.valid);
        assert(rc==PPU_OK && !value && m.queue.flips==step);
        assert(m.guest.opened && m.audio.initialized && m.pad.connected==connected);
        uint8_t packet[HB_PAD_AV_PACKET_BYTES];
        const size_t bytes=hb_pad_av_packet(&e,packet,sizeof packet);
        assert(bytes && fwrite(packet,1,bytes,f)==bytes);
    }
    HbPadSample quit;
    assert(hb_pad_av_input(HB_PAD_AV_EXIT_STEP,&quit));
    assert(hb_machine_frame_with_pad(&m,15000,0,&quit,&value,&e)==PPU_OK);
    assert(value==42 && !m.guest.opened && !m.audio.initialized && !m.pad.max_ports);
    assert(!e.scanout.valid && !e.pcm.contributions && !e.wants_tone);
    assert(fclose(f)==0);
    hb_machine_reset(&m);
}
