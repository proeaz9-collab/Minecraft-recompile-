#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t ret=99;
    for(unsigned frame=0;frame<2;frame++){
        int rc=hb_machine_frame(&m,10000,0,&ret,&e);
        if(rc || !e.scanout.valid)fprintf(stderr,"frame=%u rc=%d r3=%llu\n",frame,rc,(unsigned long long)ret);
        assert(rc==PPU_OK && ret==0 && m.guest.opened && e.scanout.valid && !e.has_clear && !e.has_scene);
        assert(e.scanout.id==(frame ? 5 : 2) && m.queue.flips==frame+1);
        for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
            uint32_t want=0xff1c3352;
            if(x>0 && x<15 && y>0 && y<8)want=frame ? (x<8 ? 0xff435ee5 : 0xfff9c649) : ((x+y)%2 ? 0xffed6545 : 0xff5dddaa);
            assert(e.scanout.argb[y*16+x]==want);
        }
    }
    assert(hb_machine_frame(&m,5000,0,&ret,&e)==PPU_OK && ret==42 && !e.scanout.valid && !m.guest.opened);
    hb_machine_reset(&m);puts("Upstream GCM display: two distinct local-memory guest buffers, pitches, ids and both visible flip returns verified.");
}
