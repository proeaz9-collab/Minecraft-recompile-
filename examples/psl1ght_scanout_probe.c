#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <unistd.h>
static uint32_t expected_texel(unsigned col,unsigned row){
    return UINT32_C(0xff000000)|((48+48*col)<<16)|((48+48*row)<<8)|(16+7*col+14*row);
}
static uint32_t first_pass(unsigned frame,unsigned x,unsigned y){
    uint32_t want=0xff1c3352;
    if(x>0 && x<15 && y>0 && y<8)want=frame ? (x<8 ? 0xff435ee5 : 0xfff9c649) : ((x+y)%2 ? 0xffed6545 : 0xff5dddaa);
    if(frame>=2 && x>=3 && x<13 && y>=2 && y<7)want=0xffb656db;
    if(frame>=3 && x>=5 && x<8 && y>=3 && y<7)want=x+y<10 ? 0xfff08030 : 0xff68d270;
    if(frame>=4 && x>=2 && x<10 && y>=2 && y<6){
        unsigned col=(9-x)/2,row=y-2;
        want=(frame>=5 && col==2 && row==1)?0xffeb1750:expected_texel(col,row);
    }
    if(frame==7 && x==5 && y==3)want=0xff12ca88;
    return want;
}
/* Optional actual guest output. Input to comparisons, never to rendering. */
static void dump(const char *path,const HBScanout *image){
    assert(image->valid);FILE *out=fopen(path,"wb");assert(out);
    assert(fprintf(out,"P6\n%d %d\n255\n",HB_SCAN_W,HB_SCAN_H)>0);
    for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++){
        uint32_t v=image->argb[i];
        assert(fputc((int)((v>>16)&255),out)!=EOF);
        assert(fputc((int)((v>>8)&255),out)!=EOF);
        assert(fputc((int)(v&255),out)!=EOF);
    }
    assert(fclose(out)==0);
}
/* Linux probe diagnostics, separate from similarly shaped iOS simulator proof.
 * These values come from the *running* guest, not the expected oracle. */
static void dump_queue(const char *path,const HBRSXQueue *q,const HBScanout *img,
                       uint64_t first_frame,uint8_t first_id){
    FILE *f=fopen(path,"w");assert(f && img->id<8);
    int rc=fprintf(f,
        "{\"execution_environment\":\"linux-host-probe\",\"app_pid\":%ld,"
        "\"left_guest_frame\":%" PRIu64 ",\"display_flips\":%" PRIu64 ","
        "\"display_id\":%u,\"first_display_id\":%u,\"display_pitch\":%u,"
        "\"public_gcm\":%s,\"scanout_valid\":%s,\"queue_drains\":%" PRIu64 ","
        "\"queue_get\":%u,\"indices_fetched\":%" PRIu64 ",\"surface_clears\":%" PRIu64 ","
        "\"clear_pixels\":%" PRIu64 ",\"surface_triangles\":%" PRIu64 ","
        "\"surface_fragments\":%" PRIu64 ",\"texture_draws\":%" PRIu64 ","
        "\"texture_samples\":%" PRIu64 ",\"local_texture_draws\":%" PRIu64 "}\n",
        (long)getpid(),first_frame,q->flips,(unsigned)img->id,(unsigned)first_id,q->slots[img->id].pitch,
        q->gcm?"true":"false",img->valid?"true":"false",q->drains,q->get,q->indices_fetched,
        q->surface_clears,q->surface_clear_pixels,q->surface_triangles,q->surface_fragments,
        q->texture_draws,q->texture_samples,q->local_texture_draws);
    assert(rc>0 && fclose(f)==0);
}
int main(void){
    const char *dir=getenv("HB_SCANOUT_FRAMES"),*final=getenv("HB_SCANOUT_PPM");
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t ret=99,first_frame=0;uint8_t first_id=0;
    for(unsigned frame=0;frame<8;frame++){
        int rc=hb_machine_frame(&m,10000,0,&ret,&e);
        if(rc || !e.scanout.valid)fprintf(stderr,"frame=%u rc=%d r3=%llu\n",frame,rc,(unsigned long long)ret);
        assert(rc==PPU_OK && ret==0 && m.guest.opened && e.scanout.valid && !e.has_clear && !e.has_scene);
        assert(e.scanout.id==((frame==0 || frame>=6) ? 2 : 5) && m.queue.flips==frame+1);
        assert(m.queue.surface_clears==(unsigned)(frame>=2)+(unsigned)(frame==7) &&
               m.queue.surface_clear_pixels==(frame>=2?50u:0u)+(unsigned)(frame==7));
        const unsigned repeats=frame>3?frame-3:0;
        assert(m.queue.texture_draws==repeats && m.queue.texture_samples==32*repeats);
        assert(m.queue.local_texture_draws==(frame>=6?frame-5:0));
        assert(m.queue.surface_triangles==(frame>=3?2:0)+2*repeats &&
               m.queue.surface_fragments==(frame>=3?12:0)+32*repeats);
        assert(m.queue.get==4096u+(frame>=2?80u:0u)+(frame>=3?112u:0u)+188u*repeats+(frame==7?72u:0u));
        for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
            uint32_t want=first_pass(frame>=6?0:frame,x,y);
            if(frame>=6 && x>=2 && x<10 && y>=2 && y<6)
                want=first_pass(frame,19-2*x,2*y-3);
            assert(e.scanout.argb[y*16+x]==want);
        }
        if(!frame){first_frame=m.queue.flips;first_id=e.scanout.id;}
        if(dir && *dir){
            char path[4096];int n=snprintf(path,sizeof path,"%s/flip-%u.ppm",dir,frame+1);
            assert(n>0 && (size_t)n<sizeof path);dump(path,&e.scanout);
            n=snprintf(path,sizeof path,"%s/scanout-proof-%u.json",dir,frame+1);
            assert(n>0 && (size_t)n<sizeof path);
            dump_queue(path,&m.queue,&e.scanout,first_frame,first_id);
        }
    }
    if(final && *final)dump(final,&e.scanout);
    assert(hb_machine_frame(&m,5000,0,&ret,&e)==PPU_OK && ret==42 && !e.scanout.valid && !m.guest.opened);
    hb_machine_reset(&m);puts("Upstream GCM display: all 1152 pixels over eight public flips, including two local render-to-texture passes and a one-pixel GPU update, verified.");
}
