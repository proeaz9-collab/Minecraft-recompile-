#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static const uint8_t palette[]={0xff,0x8a,0x1e,0x33,0xff,0x29,0x83,0x45,0xff,0x24,0x51,0x7e,0xff,0x87,0x5d,0x22};

static uint32_t texel(unsigned frame,unsigned col,unsigned row){
    static const uint32_t base[2][2]={{0xff8a1e33u,0xff298345u},{0xff24517eu,0xff875d22u}};
    return base[row][col]+frame*(row?0x00000826u:0x00100400u);
}
static void dump(unsigned frame,const HBScanout *b){
    const char *out=getenv("HB_SPU_TEXTURE_FRAMES");
    if(!out || !*out)return;
    char path[4096];int n=snprintf(path,sizeof path,"%s/spu-texture-%u.ppm",out,frame);
    assert(n>0 && (size_t)n<sizeof path);
    FILE *f=fopen(path,"wb");assert(f && fprintf(f,"P6\n16 9\n255\n")>0);
    for(unsigned i=0;i<16*9;i++){
        uint32_t p=b->argb[i];
        assert(fputc((p>>16)&255,f)!=EOF && fputc((p>>8)&255,f)!=EOF && fputc(p&255,f)!=EOF);
    }
    assert(fclose(f)==0);
}
static void rejected(const uint8_t *pal,size_t pn,const uint8_t *spu,size_t sn,unsigned reason){
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t result=0;
    if(pal)assert(cell_fs_mount(&m.files,"/app_home/texture.argb",pal,pn));
    if(spu)assert(cell_fs_mount(&m.files,"/app_home/texture-worker.elf",spu,sn));
    assert(hb_machine_frame(&m,15000,0,&result,&e)==PPU_OK && result==reason);
    assert(!m.guest.opened && !m.queue.flips && !e.scanout.valid && !e.has_scene && !e.has_clear);
    hb_machine_reset(&m);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);
    uint8_t worker[512];size_t n=fread(worker,1,sizeof worker,f);
    assert(n>0x100 && n<sizeof worker && feof(f) && fclose(f)==0);
    rejected(NULL,0,worker,n,10);
    rejected(palette,sizeof palette-1,worker,n,11);
    rejected(palette,sizeof palette,NULL,0,17);
    rejected(palette,sizeof palette,worker,n-1,17);
    HBGuestMachine m={0};
    assert(cell_fs_mount(&m.files,"/app_home/texture.argb",palette,sizeof palette));
    assert(cell_fs_mount(&m.files,"/app_home/texture-worker.elf",worker,n));
    for(unsigned frame=0;frame<3;frame++){
        HBGuestEffects e={0};uint64_t r=0;
        int rc=hb_machine_frame(&m,15000,0,&r,&e);
        if(rc || r || !e.scanout.valid)fprintf(stderr,"frame=%u status=%d result=%llu\n",frame,rc,(unsigned long long)r);
        assert(rc==PPU_OK && r==0 && e.scanout.valid && e.scanout.id==4 && !e.has_scene && !e.has_clear);
        assert(m.queue.flips==frame+1 && m.queue.drains==frame+2 && m.queue.surface_clears==1);
        assert(m.queue.texture_draws==frame+1 && m.queue.texture_samples==32*(frame+1) &&
               m.queue.surface_triangles==2*(frame+1));
        for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
            uint32_t want=x>=4 && x<12 && y>=2 && y<6?texel(frame,(x-4)/4,(y-2)/2):0xff152237u;
            assert(e.scanout.argb[y*16+x]==want);
        }
        const PpuSpuGroups *book=&m.guest.cpu.spu_groups;
        assert(book->slots[0].threads==2 && !book->slots[0].awaiting_join &&
               !book->slots[0].ready[0].exit_ready && !book->slots[0].ready[1].exit_ready);
        assert(book->images[0].refs==2 && !book->images[0].open);
        uint64_t sample,guard;
        assert(ppu_read(&m.guest.cpu,(uint64_t)m.queue.mem_base+0x80000,4,&sample)==PPU_OK && sample==texel(frame,0,0));
        assert(ppu_read(&m.guest.cpu,(uint64_t)m.queue.mem_base+0x80048,4,&guard)==PPU_OK && guard==0x0055ff00u);
        dump(frame,&e.scanout);
    }
    HBGuestEffects e={0};uint64_t r=0;
    assert(hb_machine_frame(&m,15000,0,&r,&e)==PPU_OK && r==42 && !e.scanout.valid && !m.guest.opened);
    hb_machine_reset(&m);
    puts("Public SPU texture: 432 verified texels, two exact 32-pixel changes with DMA, safe asset rejection, unchanged guards and cleanup.");
}
