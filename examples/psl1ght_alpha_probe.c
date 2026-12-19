#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void save(const char *out,unsigned step,const HBScanout *s){
    char path[4096];int n=snprintf(path,sizeof path,"%s/alpha-%u.argb",out,step);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *f=fopen(path,"wb");assert(f);
    for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++)
        for(unsigned k=4;k>0;k--)assert(fputc((s->argb[i]>>(8*(k-1)))&255,f)!=EOF);
    assert(fclose(f)==0);
}

int main(int argc,char **argv){
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t r=0;
    assert(argc==1 || (argc==2 && !strcmp(argv[1],"--bad-alpha")));
    if(argc==2){
        assert(hb_machine_frame(&m,10000,0,&r,&e)==PPU_SYSCALL);
        assert(!m.guest.opened && !e.scanout.valid && !m.queue.flips);
        hb_machine_reset(&m);
        puts("GCM alpha: invalid reference rejected before scanout.");
        return 0;
    }
    static const uint32_t src[]={0x00b04315u,0x7f237699u,0x80dc8444u,0xff40b985u};
    static const unsigned masks[]={0,3,4,7,8,11,12,15,15};
    const char *out=getenv("HB_ALPHA_FRAMES");
    unsigned cumulative=0;
    for(unsigned mode=0;mode<9;mode++){
        const int rc=hb_machine_frame(&m,10000,0,&r,&e);
        if(rc || !e.scanout.valid)fprintf(stderr,"alpha mode %u: rc=%d result=%llu\n",mode,rc,(unsigned long long)r);
        assert(rc==PPU_OK && r==0 && e.scanout.valid && e.scanout.id==4 && !e.has_clear && !e.has_scene);
        unsigned drawn=0;
        for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
            uint32_t want=0xff273a55u;
            if(x>=4 && x<12 && y>=2 && y<6){
                const unsigned id=(x-4)/4+2*((y-2)/2);
                if(masks[mode]&(1u<<id)){want=src[id];drawn++;}
            }
            assert(e.scanout.argb[y*16+x]==want);
        }
        cumulative+=drawn;
        assert(m.queue.flips==mode+1 && m.queue.texture_draws==mode+1 &&
               m.queue.texture_samples==32*(mode+1) && m.queue.surface_fragments==cumulative &&
               m.queue.alpha_rejected==m.queue.texture_samples-cumulative);
        if(out && *out)save(out,mode,&e.scanout);
    }
    assert(hb_machine_frame(&m,10000,0,&r,&e)==PPU_OK && r==42 && !e.scanout.valid);
    hb_machine_reset(&m);
    puts("GCM alpha: eight comparisons plus disabled state, exact pixels and sample/rejection counters verified.");
}
