#include "GuestBridge.h"
#include "HostSurface.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {float x,y;bool pressed;unsigned expect_x,expect_y;} Step;
static const Step path_a[]={
    {.x=.5f,.y=.5f,.expect_x=7,.expect_y=4},
    {.x=0,.y=0,.expect_x=0,.expect_y=0},
    {.x=1,.y=1,.pressed=true,.expect_x=14,.expect_y=7},
    {.x=1,.y=1,.pressed=true,.expect_x=14,.expect_y=7},
    {.x=1,.y=1,.expect_x=14,.expect_y=7},
    {.x=.25f,.y=.75f,.expect_x=3,.expect_y=5}
};
static const Step path_b[]={
    {.x=1,.y=0,.pressed=true,.expect_x=14,.expect_y=0},
    {.x=0,.y=1,.expect_x=0,.expect_y=7},
    {.x=.25f,.y=.25f,.pressed=true,.expect_x=3,.expect_y=2},
    {.x=0,.y=1,.expect_x=0,.expect_y=7},
    {.x=0,.y=1,.expect_x=0,.expect_y=7},
    {.x=.75f,.y=.5f,.pressed=true,.expect_x=11,.expect_y=4}
};
/* Original mounted files contain little-endian A8R8G8B8 triplets. */
static const uint8_t pal_a[]={0x42,0x2e,0x16,0xff,0x71,0xe6,0x48,0xff,0x9c,0x43,0xfa,0xff};
static const uint8_t pal_b[]={0x51,0x13,0x24,0xff,0xad,0xc4,0xf7,0xff,0xd9,0xd1,0x36,0xff};

static void dump(const char *dir,char name,unsigned k,const HBScanout *image){
    char path[4096];int n=snprintf(path,sizeof path,"%s/marker-%c-%u.ppm",dir,name,k);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *f=fopen(path,"wb");assert(f);
    assert(fprintf(f,"P6\n16 9\n255\n")>0);
    for(unsigned i=0;i<16*9;i++){
        uint32_t p=image->argb[i];
        assert(fputc((p>>16)&255,f)!=EOF && fputc((p>>8)&255,f)!=EOF && fputc(p&255,f)!=EOF);
    }
    assert(fclose(f)==0);
}

static void frame(HBGuestMachine *m,const Step *s,unsigned step,uint32_t bg,uint32_t idle,uint32_t down,
                  const char *dir,char name){
    HBGuestEffects effects={0};uint64_t result=0xff;
    int rc=hb_machine_frame(m,12000,hb_guest_input(s->x,s->y,s->pressed),&result,&effects);
    if(rc || result || !effects.scanout.valid)
        fprintf(stderr,"view=%c step=%u rc=%d guest=%llu\n",name,step,rc,(unsigned long long)result);
    assert(rc==PPU_OK && result==0 && m->guest.opened);
    assert(!effects.has_scene && !effects.has_clear && effects.scanout.valid && effects.scanout.id==3);
    assert(m->queue.gcm && m->queue.slots[3].pitch==128 && m->queue.flips==step+1);
    assert(!m->queue.flip_pending && m->queue.flip_status_resets==step+1 && m->queue.flip_status_reads==2*step+1);
    assert(m->queue.drains==2*(step+1) && m->queue.get==4096+144*(step+1));
    assert(m->queue.surface_clears==2*(step+1) && m->queue.surface_clear_pixels==148*(step+1));
    assert(m->pad.max_ports==1 && m->pad.port0.reported);
    for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
        const bool spot=x>=s->expect_x && x<s->expect_x+2 && y>=s->expect_y && y<s->expect_y+2;
        assert(effects.scanout.argb[y*16+x]==(spot?(s->pressed?down:idle):bg));
    }
    uint8_t composed[HB_WIDTH*HB_HEIGHT*4];
    assert(hb_scanout_bgra(effects.scanout.argb,16*9,composed,sizeof composed));
    for(unsigned y=0;y<HB_HEIGHT;y++)for(unsigned x=0;x<HB_WIDTH;x++){
        uint32_t expected=effects.scanout.argb[y/16*16+x/16];
        size_t at=((size_t)y*HB_WIDTH+x)*4;
        assert(composed[at]==(uint8_t)expected && composed[at+1]==(uint8_t)(expected>>8) &&
               composed[at+2]==(uint8_t)(expected>>16) && composed[at+3]==(uint8_t)(expected>>24));
    }
    uint64_t guard=0;
    assert(ppu_read(&m->guest.cpu,HB_LOCAL_BASE+4096+128*s->expect_y+64,4,&guard)==PPU_OK && guard==0xffb037df);
    if(dir && *dir)dump(dir,name,step+1,&effects.scanout);
}

static void finish(HBGuestMachine *m){
    HBGuestEffects effects={0};uint64_t result=0;
    assert(hb_machine_frame(m,12000,0,&result,&effects)==PPU_OK && result==42);
    assert(!effects.scanout.valid && !m->guest.opened && !m->queue.bound && !m->pad.max_ports);
    hb_machine_reset(m);
}

static void rejected(const uint8_t *data,size_t n,unsigned code){
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t ret=0;
    if(data)assert(cell_fs_mount(&m.files,"/app_home/marker.rgb",data,n));
    assert(hb_machine_frame(&m,12000,0,&ret,&e)==PPU_OK && ret==code);
    assert(!e.scanout.valid && !m.guest.opened && !m.queue.bound && !m.pad.max_ports);
    hb_machine_reset(&m);
}

int main(void){
    static const uint8_t transparent[]={0x42,0x2e,0x16,0,0x71,0xe6,0x48,0xff,0x9c,0x43,0xfa,0xff};
    rejected(NULL,0,11);
    rejected(pal_a,sizeof pal_a-1,12);
    rejected(transparent,sizeof transparent,13);
    const char *dir=getenv("HB_MARKER_FRAMES");
    HBGuestMachine a={0},b={0};
    assert(cell_fs_mount(&a.files,"/app_home/marker.rgb",pal_a,sizeof pal_a));
    assert(cell_fs_mount(&b.files,"/app_home/marker.rgb",pal_b,sizeof pal_b));
    for(unsigned j=0;j<HB_MARKER_STEPS;j++){
        float x,y;bool pressed;
        assert(hb_marker_probe_input(j,&x,&y,&pressed));
        assert(x==path_a[j].x && y==path_a[j].y && pressed==path_a[j].pressed);
        frame(&a,&path_a[j],j,0xff162e42,0xff48e671,0xfffa439c,dir,'a');
        frame(&b,&path_b[j],j,0xff241351,0xfff7c4ad,0xff36d1d9,dir,'b');
    }
    finish(&a);finish(&b);
    puts("PSL1GHT controller marker: 1728 exact texels over 12 flips, two isolated guests, flip status, hold/release, pitch guard and three bad palettes verified.");
}
