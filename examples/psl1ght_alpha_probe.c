#include "AlphaHost.h"
#include "HostSurface.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void save(const char *out,unsigned step,const HBScanout *s){
    char path[4096];int n=snprintf(path,sizeof path,"%s/alpha-%u.argb",out,step);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *f=fopen(path,"wb");assert(f);
    uint8_t raw[HB_ALPHA_ARGB_BYTES];
    assert(hb_alpha_argb(s,raw,sizeof raw) && fwrite(raw,1,sizeof raw,f)==sizeof raw && fclose(f)==0);
    n=snprintf(path,sizeof path,"%s/alpha-%u.bgra",out,step);
    assert(n>0 && (size_t)n<sizeof path);
    f=fopen(path,"wb");assert(f);
    static uint8_t preview[HB_WIDTH*HB_HEIGHT*4];
    assert(hb_alpha_preview(s,preview,sizeof preview) && fwrite(preview,1,sizeof preview,f)==sizeof preview && fclose(f)==0);
}

int main(int argc,char **argv){
    HBGuestMachine m={0};HBScanout scanout={0};uint64_t r=0;
    assert(argc==1 || (argc==2 && !strcmp(argv[1],"--bad-alpha")));
    if(argc==2){
        assert(!hb_alpha_step(&m,1,&r,&scanout) && m.failure==PPU_SYSCALL);
        assert(!m.guest.opened && !scanout.valid && !m.queue.flips);
        hb_machine_reset(&m);
        puts("GCM alpha: invalid reference rejected before scanout.");
        return 0;
    }
    static const uint32_t src[]={0x00b04315u,0x7f237699u,0x80dc8444u,0xff40b985u};
    static const unsigned masks[]={0,3,4,7,8,11,12,15,15};
    const char *out=getenv("HB_ALPHA_FRAMES");
    unsigned cumulative=0;
    assert(!hb_alpha_step(&m,2,&r,&scanout) && !m.guest.opened && !m.failure);
    for(unsigned mode=0;mode<HB_ALPHA_FRAMES;mode++){
        const bool ok=hb_alpha_step(&m,mode+1,&r,&scanout);
        if(!ok)fprintf(stderr,"alpha mode %u: failure=%d result=%llu\n",mode,m.failure,(unsigned long long)r);
        assert(ok);
        unsigned drawn=0;
        for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
            uint32_t want=0xff273a55u;
            if(x>=4 && x<12 && y>=2 && y<6){
                const unsigned id=(x-4)/4+2*((y-2)/2);
                if(masks[mode]&(1u<<id)){want=src[id];drawn++;}
            }
            assert(scanout.argb[y*16+x]==want);
        }
        cumulative+=drawn;
        assert(m.queue.flips==mode+1 && m.queue.texture_draws==mode+1 &&
               m.queue.texture_samples==32*(mode+1) && m.queue.surface_fragments==cumulative &&
               m.queue.alpha_rejected==m.queue.texture_samples-cumulative);
        if(out && *out)save(out,mode+1,&scanout);
    }
    assert(hb_alpha_step(&m,HB_ALPHA_FRAMES+1,&r,&scanout) && r==42 && !scanout.valid);
    assert(!hb_alpha_step(&m,HB_ALPHA_FRAMES+1,&r,&scanout));
    hb_machine_reset(&m);
    puts("GCM alpha: eight comparisons plus disabled state, exact pixels and sample/rejection counters verified.");
}
