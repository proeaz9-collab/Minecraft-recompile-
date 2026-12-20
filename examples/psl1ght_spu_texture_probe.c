#include "SPUTextureHost.h"
#include "HostSurface.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t texel(unsigned frame,unsigned col,unsigned row,bool control,bool swapped,bool mailbox){
    static const uint32_t base[2][2][2]={
        {{0xff8a1e33u,0xff298345u},{0xff24517eu,0xff875d22u}},
        {{0xff1c668cu,0xffb44f40u},{0xff507340u,0xff472b86u}}
    };
    const unsigned palette=(!mailbox && frame==2)!=swapped;
    const bool changed=mailbox ? frame==2 : frame!=0;
    const uint32_t delta=changed && !(control && col) ? (row?0x00000826u:0x00100400u) : 0;
    return base[palette][row][col]+delta;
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
    if(getenv("HB_SPU_TEXTURE_BGRA")){
        n=snprintf(path,sizeof path,"%s/spu-texture-%u.bgra",out,frame);
        assert(n>0 && (size_t)n<sizeof path);
        static uint8_t pixels[HB_WIDTH*HB_HEIGHT*4];
        assert(hb_scanout_bgra(b->argb,16*9,pixels,sizeof pixels));
        f=fopen(path,"wb");assert(f);
        assert(fwrite(pixels,1,sizeof pixels,f)==sizeof pixels && fclose(f)==0);
    }
}
static void rejected(const uint8_t *pack,size_t pn,const uint8_t *spu,size_t sn,unsigned reason){
    HBGuestMachine m={0};HBGuestEffects e={0};uint64_t result=0;
    if(pack)assert(cell_fs_mount(&m.files,"/app_home/packs/texture.hbpack",pack,pn));
    if(spu)assert(cell_fs_mount(&m.files,"/app_home/texture-worker.elf",spu,sn));
    assert(hb_machine_frame(&m,15000,0,&result,&e)==PPU_OK && result==reason);
    assert(!m.guest.opened && !m.queue.flips && !m.queue.texture_draws &&
           !e.scanout.valid && !e.has_scene && !e.has_clear);
    hb_machine_reset(&m);
}
static void check_frames(const uint8_t *pack,const uint8_t *worker,size_t n,bool control,bool swapped,bool mailbox){
    HBGuestMachine m={0};
    assert(!hb_spu_texture_mount(&m,pack,HB_SPU_TEXTURE_PACK_BYTES,worker,n-1,mailbox) && m.files.count==0);
    assert(!hb_spu_texture_mount(&m,pack,HB_SPU_TEXTURE_PACK_BYTES,NULL,n,mailbox) && m.files.count==0);
    assert(hb_spu_texture_mount(&m,pack,HB_SPU_TEXTURE_PACK_BYTES,worker,n,mailbox));
    {
        uint64_t r=99;HBScanout b={0};
        assert(!hb_spu_texture_step(&m,2,&r,&b) && r==99 && !b.valid && !m.guest.opened);
    }
    uint32_t previous[16*9]={0};
    for(unsigned frame=0;frame<3;frame++){
        HBScanout b={0};uint64_t r=0;
        const bool ok=hb_spu_texture_step(&m,frame+1,&r,&b);
        if(!ok)fprintf(stderr,"frame=%u machine failure=%d result=%llu\n",frame,m.failure,(unsigned long long)r);
        assert(ok && r==0 && b.valid && b.id==4);
        assert(m.queue.flips==frame+1 && m.queue.drains==frame+2 && m.queue.surface_clears==1);
        assert(m.queue.texture_draws==frame+1 && m.queue.texture_samples==32*(frame+1) &&
               m.queue.surface_triangles==2*(frame+1));
        unsigned changed=0;
        for(unsigned y=0;y<9;y++)for(unsigned x=0;x<16;x++){
            const unsigned i=y*16+x;
            uint32_t want=x>=4 && x<12 && y>=2 && y<6?texel(frame,(x-4)/4,(y-2)/2,control,swapped,mailbox):0xff152237u;
            assert(b.argb[i]==want);
            if(frame && b.argb[i]!=previous[i])changed++;
            previous[i]=b.argb[i];
        }
        assert(changed==(mailbox ? (frame==2 ? 32u : 0u) :
                                  (frame ? (frame==1 && control ? 16u : 32u) : 0u)));
        const PpuSpuGroups *book=&m.guest.cpu.spu_groups;
        assert(book->slots[0].threads==2 && !book->slots[0].execution && !book->slots[0].awaiting_join &&
               !book->slots[0].ready[0].exit_ready && !book->slots[0].ready[1].exit_ready);
        assert(book->images[0].refs==2 && !book->images[0].open);
        uint64_t sample,guard;
        assert(ppu_read(&m.guest.cpu,(uint64_t)m.queue.mem_base+0x80000,4,&sample)==PPU_OK && sample==texel(frame,0,0,control,swapped,mailbox));
        assert(ppu_read(&m.guest.cpu,(uint64_t)m.queue.mem_base+0x80044,4,&sample)==PPU_OK && sample==texel(frame,1,1,control,swapped,mailbox));
        assert(ppu_read(&m.guest.cpu,(uint64_t)m.queue.mem_base+0x80048,4,&guard)==PPU_OK && guard==0x0055ff00u);
        if(!swapped)dump(frame,&b);
    }
    HBScanout b={0};uint64_t r=0;
    assert(hb_spu_texture_step(&m,4,&r,&b) && r==42 && !b.valid && !m.guest.opened);
    assert(!hb_spu_texture_step(&m,4,&r,&b) && r==42 && !b.valid && !m.guest.opened);
    hb_machine_reset(&m);
}

int main(int argc,char **argv){
    const bool control=argc==4 && !strcmp(argv[3],"--no-retarget");
    const bool mailbox=argc==4 && !strcmp(argv[3],"--mailbox");
    assert(argc==3 || control || mailbox);
    FILE *f=fopen(argv[1],"rb");assert(f);
    uint8_t worker[HB_SPU_TEXTURE_MAILBOX_WORKER_BYTES+1];size_t n=fread(worker,1,sizeof worker,f);
    assert(n==(mailbox ? HB_SPU_TEXTURE_MAILBOX_WORKER_BYTES : HB_SPU_TEXTURE_WORKER_BYTES) && feof(f) && fclose(f)==0);
    uint8_t pack[HB_SPU_TEXTURE_PACK_BYTES+1],alt[HB_SPU_TEXTURE_PACK_BYTES];
    f=fopen(argv[2],"rb");assert(f);
    assert(fread(pack,1,sizeof pack,f)==sizeof alt && feof(f) && fclose(f)==0);
    rejected(NULL,0,worker,n,10);
    rejected(pack,15,worker,n,11);
    rejected(pack,59,worker,n,12);
    rejected(pack,sizeof alt,NULL,0,17);
    rejected(pack,sizeof alt,worker,n-1,17);
    memcpy(alt,pack,sizeof alt);alt[0]='X';
    rejected(alt,sizeof alt,worker,n,12);
    memcpy(alt,pack,sizeof alt);alt[11]=60; /* first offset points past the pack */
    rejected(alt,sizeof alt,worker,n,12);
    memcpy(alt,pack,sizeof alt);alt[15]=24; /* second region overlaps first */
    rejected(alt,sizeof alt,worker,n,12);
    memcpy(alt,pack,sizeof alt);alt[44]=0; /* invalid alpha in second palette */
    rejected(alt,sizeof alt,worker,n,12);
    check_frames(pack,worker,n,control,false,mailbox);
    memcpy(alt,pack,sizeof alt);
    memcpy(alt+8,pack+12,4);memcpy(alt+12,pack+8,4);
    check_frames(alt,worker,n,control,true,mailbox);
    if(mailbox)puts("Mailbox SPU texture: rollback kept all pixels, valid command changed 32, guest exit 42.");
    else if(control)puts("SPU texture control: no edit at DMA pause changes 16 pixels; the indexed palette swap still changes 32.");
    else puts("Indexed SPU texture: two palettes change rendered pixels, swapping only offsets reverses them, and malformed packs never flip.");
}
