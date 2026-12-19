#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint32_t expected_texel(unsigned col,unsigned row){
    return UINT32_C(0xff000000)|((48+48*col)<<16)|((48+48*row)<<8)|(16+7*col+14*row);
}
int main(void){
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t ret=99;
    for(unsigned frame=0;frame<6;frame++){
        int rc=hb_machine_frame(&m,10000,0,&ret,&e);
        if(rc || !e.scanout.valid)fprintf(stderr,"frame=%u rc=%d r3=%llu\n",frame,rc,(unsigned long long)ret);
        assert(rc==PPU_OK && ret==0 && m.guest.opened && e.scanout.valid && !e.has_clear && !e.has_scene);
        assert(e.scanout.id==(frame ? 5 : 2) && m.queue.flips==frame+1);
        assert(m.queue.surface_clears==(frame>=2) && m.queue.surface_clear_pixels==(frame>=2?50:0));
        const unsigned repeats=frame>3?frame-3:0;
        assert(m.queue.texture_draws==repeats && m.queue.texture_samples==32*repeats);
        assert(m.queue.surface_triangles==(frame>=3?2:0)+2*repeats &&
               m.queue.surface_fragments==(frame>=3?12:0)+32*repeats);
        assert(m.queue.get==4096u+(frame>=2?80u:0u)+(frame>=3?112u:0u)+188u*repeats);
        for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
            uint32_t want=0xff1c3352;
            if(x>0 && x<15 && y>0 && y<8)want=frame ? (x<8 ? 0xff435ee5 : 0xfff9c649) : ((x+y)%2 ? 0xffed6545 : 0xff5dddaa);
            if(frame>=2 && x>=3 && x<13 && y>=2 && y<7)want=0xffb656db;
            if(frame>=3 && x>=5 && x<8 && y>=3 && y<7)want=x+y<10 ? 0xfff08030 : 0xff68d270;
            if(frame>=4 && x>=2 && x<10 && y>=2 && y<6){
                unsigned col=(9-x)/2,row=y-2;
                want=(frame==5 && col==2 && row==1)?0xffeb1750:expected_texel(col,row);
            }
            assert(e.scanout.argb[y*16+x]==want);
        }
    }
    /* Optional reproducible evidence from the actual translated guest output,
     * never used as a renderer input. */
    const char *dest=getenv("HB_SCANOUT_PPM");
    if(dest && *dest){
        FILE *out=fopen(dest,"wb");assert(out);
        assert(fprintf(out,"P6\n%d %d\n255\n",HB_SCAN_W,HB_SCAN_H)>0);
        for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++){
            uint32_t v=e.scanout.argb[i];
            assert(fputc((int)((v>>16)&255),out)!=EOF);
            assert(fputc((int)((v>>8)&255),out)!=EOF);
            assert(fputc((int)(v&255),out)!=EOF);
        }
        assert(fclose(out)==0);
    }
    assert(hb_machine_frame(&m,5000,0,&ret,&e)==PPU_OK && ret==42 && !e.scanout.valid && !m.guest.opened);
    hb_machine_reset(&m);puts("Upstream GCM display: two distinct local-memory guest buffers, six public flips, scissored target/flat arrays and live pitched guest texture verified.");
}
