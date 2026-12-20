#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>

int main(int argc,char **argv){
    assert(argc==2);
    static const char *const names[]={"/app_home/mail-first.elf","/app_home/mail-second.elf",
                                      "/app_home/mail-budget.elf"};
    CellFs fs={0};
    uint8_t files[3][8192];
    for(unsigned i=0;i<3;i++){
        char path[4096];
        int n=snprintf(path,sizeof path,"%s/%s",argv[1],names[i]+10);
        assert(n>0 && (size_t)n<sizeof path);
        FILE *f=fopen(path,"rb");assert(f);
        size_t size=fread(files[i],1,sizeof files[i],f);
        assert(size>0x100 && size<sizeof files[i] && feof(f) && fclose(f)==0);
        assert(cell_fs_mount(&fs,names[i],files[i],size));
    }
    PpuSession ppu={0};
    uint64_t value=0;
    /* Exit one host session early while a real guest's worker is parked. */
    assert(ppu_session_open(&ppu)==PPU_OK);
    unsigned waited=0;
    for(unsigned i=0;i<3000;i++){
        const int rc=ppu_session_step(&ppu,1,&value,ppu_lv2_dispatch,&fs);
        if(rc!=PPU_BUDGET)fprintf(stderr,"before mailbox park: PPU rc=%d syscall=%" PRIu64 "\n",rc,ppu.cpu.r[11]);
        assert(rc==PPU_BUDGET);
        if(ppu.cpu.spu_groups.slots[0].execution){waited=1;break;}
    }
    assert(waited);
    ppu_session_close(&ppu);
    /* Independent scalar model for the two observable output words. */
    const uint32_t a=41u+7u+100u,b=100u+7u+100u;
    const uint64_t expected=((uint64_t)a<<32)|b;
    for(unsigned repeat=0;repeat<2;repeat++){
        assert(ppu_session_open(&ppu)==PPU_OK);
        int rc=ppu_session_step(&ppu,30000,&value,ppu_lv2_dispatch,&fs);
        if(rc || value!=expected)
            fprintf(stderr,"mailbox run %u: PPU rc=%d result=%#" PRIx64 "\n",repeat,rc,value);
        assert(rc==PPU_OK && value==expected && ppu.cpu.spu_groups.serial==3);
        for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)
            assert(!ppu.cpu.spu_groups.slots[i].id && !ppu.cpu.spu_groups.slots[i].execution);
        for(unsigned i=0;i<PPU_SPU_IMAGES_MAX;i++)assert(!ppu.cpu.spu_groups.images[i].elf);
        ppu_session_close(&ppu);
    }
    printf("Public mailbox and DMA: independent results %" PRIu32 "/%" PRIu32
           "; FIFO, cross-wait rollback, cumulative budget and close while waiting verified.\n",a,b);
}
