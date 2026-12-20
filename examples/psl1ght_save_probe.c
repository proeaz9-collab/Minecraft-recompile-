#define _POSIX_C_SOURCE 200809L
#include "GuestBridge.h"
#include "GuestSave.h"
#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static HBGuestMachine machine;

int main(int argc,char **argv){
    assert(argc==3);
    const char *mode=argv[1],*root=argv[2];
    HBSaveDirectory *store=hb_save_open(&machine.files,root);
    if(!strcmp(mode,"reject")){
        assert(!store);
        puts("rejected");
        return 0;
    }
    assert(store && cell_fs_mount(&machine.files,"/app_home/probe.txt","immutable",9));
    uint64_t result=0;
    if(!strcmp(mode,"fault")){
        result=777;
        assert(hb_machine_frame(&machine,20000,0x0100ff00,&result,NULL)==PPU_OK);
        assert(machine.guest.opened && machine.files.save->pending);
        char path[4096];
        int len=snprintf(path,sizeof path,"%s/state.bin",root);
        assert(len>0 && (size_t)len<sizeof path);
        FILE *file=fopen(path,"rb");
        assert(file && fseek(file,7,SEEK_SET)==0 && fgetc(file)==1 && fclose(file)==0);
        result=777;
        assert(hb_machine_frame(&machine,20000,0,&result,NULL)==PPU_MEMORY);
        assert(!machine.guest.opened && !machine.files.save->pending && result==777);
        puts("rolled back after yield");
    }else if(!strcmp(mode,"frame")){
        assert(hb_machine_frame(&machine,20000,0x0100fe00u,&result,NULL)==PPU_OK);
        assert(machine.guest.opened && machine.files.save->exists && !machine.files.save->pending);
        puts("committed before next frame");
    }else if(!strcmp(mode,"commit-fails")){
        char path[4096];
        int len=snprintf(path,sizeof path,"%s/state.bin",root);
        assert(len>0 && (size_t)len<sizeof path);
        assert(symlink("protected-local-control",path)==0);
        result=777;
        assert(hb_machine_frame(&machine,20000,0x01000000,&result,NULL)==PPU_STATE);
        assert(!machine.files.save->exists && !machine.files.save->pending && result==777);
        puts("write refused");
    }else{
        assert(!strcmp(mode,"read") || !strcmp(mode,"write"));
        assert(hb_machine_frame(&machine,20000,!strcmp(mode,"write")?0x01000000u:0,&result,NULL)==PPU_OK);
        assert(!machine.guest.opened && !machine.files.save->pending);
        printf("%" PRIu64 "\n",result);
    }
    hb_machine_reset(&machine);
    hb_save_close(store);
    return 0;
}
