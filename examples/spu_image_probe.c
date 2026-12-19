#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc,char **argv){
    assert(argc==2);
    uint8_t good[512],bad[512];
    FILE *f=fopen(argv[1],"rb");assert(f);
    size_t n=fread(good,1,sizeof good,f);assert(n>0x100 && n<sizeof good && feof(f) && fclose(f)==0);
    memcpy(bad,good,n);bad[18]=0;bad[19]=21; /* wrong ELF machine, not a protected input */
    PpuSession sessions[2]={0};
    for(unsigned repeat=0;repeat<2;repeat++){
        PpuSession *guest=&sessions[repeat];CellFs fs={0};
        assert(cell_fs_mount(&fs,"/app_home/worker.elf",good,n));
        assert(cell_fs_mount(&fs,"/app_home/damaged.elf",bad,n));
        assert(cell_fs_mount(&fs,"/app_home/short.elf",good,n-1));
        uint64_t r=0;assert(ppu_session_open(guest)==PPU_OK);
        int code=ppu_session_step(guest,12000,&r,ppu_lv2_dispatch,&fs);
        if(code!=PPU_OK || r!=42)fprintf(stderr,"run=%u, code=%d, guest=%llu\n",repeat,code,(unsigned long long)r);
        assert(code==PPU_OK && r==42);
        PpuSpuGroups *book=&guest->cpu.spu_groups;
        assert(book->serial==2 && book->image_serial==6);
        const PpuSpuGroup *group=&book->slots[0];
        assert(group->id && group->threads==1 && group->ready[0].image==1);
        for(unsigned j=1;j<PPU_SPU_GROUP_CAP;j++)assert(!book->slots[j].id);
        const PpuSpuImage *im=&book->images[0];
        assert(im->id && im->elf && im->elf!=good && im->refs==1 && !im->open);
        assert(im->entry==0x200 && im->segments==2 && im->length==n && !memcmp(im->elf,good,n));
        const uint64_t expected[]={UINT64_C(0x1122334455667788),27,UINT64_C(0x89abcdef01234567),42};
        assert(!memcmp(group->ready[0].args,expected,sizeof expected));
        for(unsigned j=1;j<PPU_SPU_IMAGES_MAX;j++)assert(!book->images[j].elf);
    }
    assert(sessions[0].cpu.spu_groups.images[0].elf!=sessions[1].cpu.spu_groups.images[0].elf);
    ppu_session_close(&sessions[0]);
    assert(!sessions[0].cpu.spu_groups.slots[0].id && !sessions[0].cpu.spu_groups.images[0].elf);
    good[0]=0; /* The mounted source has ended; the owned snapshot must remain. */
    assert(sessions[1].cpu.spu_groups.images[0].elf[0]==0x7f);
    ppu_session_close(&sessions[1]);
    assert(!sessions[1].cpu.spu_groups.slots[0].id && !sessions[1].cpu.spu_groups.images[0].elf);
    puts("Original SPU preparation: open/info/close, copy+BSS, thread arguments, image lifetime, bad input and isolated cleanup passed (no execution).");
}
