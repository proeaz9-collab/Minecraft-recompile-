#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>

int main(int argc,char **argv){
    assert(argc==2);
    static const char *const names[]={"/app_home/whole.elf","/app_home/narrow.elf",
                                      "/app_home/late.elf","/app_home/limit.elf",
                                      "/app_home/insert.elf","/app_home/insertlate.elf",
                                      "/app_home/gather.elf","/app_home/gatherbad.elf",
                                      "/app_home/scatter.elf","/app_home/scatterbad.elf",
                                      "/app_home/scatterlate.elf","/app_home/paused.elf",
                                      "/app_home/pausedbad.elf","/app_home/pausedstop.elf",
                                      "/app_home/scatterpause.elf","/app_home/scatterpausebad.elf"};
    enum { file_count=sizeof names/sizeof *names };
    uint8_t files[file_count][1024];size_t sizes[file_count];
    for(unsigned i=0;i<file_count;i++){
        char name[4096];
        int n=snprintf(name,sizeof name,"%s%s",argv[1],names[i]+9);
        assert(n>0 && (size_t)n<sizeof name);
        FILE *f=fopen(name,"rb");assert(f);
        sizes[i]=fread(files[i],1,sizeof files[i],f);
        assert(sizes[i]>0x100 && sizes[i]<sizeof files[i] && feof(f) && fclose(f)==0);
    }
    for(unsigned repeat=0;repeat<2;repeat++){
        PpuSession ppu={0};CellFs fs={0};
        assert(ppu_session_open(&ppu)==PPU_OK);
        for(unsigned i=0;i<file_count;i++)assert(cell_fs_mount(&fs,names[i],files[i],sizes[i]));
        uint64_t result=0;
        int rc=ppu_session_step(&ppu,30000,&result,ppu_lv2_dispatch,&fs);
        if(rc || result!=42)fprintf(stderr,"run %u: PPU rc=%d guest exit=%llu\n",repeat,rc,(unsigned long long)result);
        assert(rc==PPU_OK && result==42 && ppu.cpu.spu_groups.serial==20);
        for(unsigned i=0;i<PPU_SPU_GROUP_CAP;i++)assert(!ppu.cpu.spu_groups.slots[i].id);
        for(unsigned i=0;i<PPU_SPU_IMAGES_MAX;i++)assert(!ppu.cpu.spu_groups.images[i].elf);
        ppu_session_close(&ppu);
    }
    puts("Original LV2 DMA: checked GET/PUT lists, cooperative pause/resume, editable descriptors and rollback.");
}
