#include "GuestBridge.h"
#include <assert.h>
#include <stdio.h>

static void released(const HBGuestMachine *m) {
    for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!m->files.fd[i].asset);
}
static void invalid(const uint8_t *bytes,size_t size,uint64_t want) {
    HBGuestMachine m={0}; HBGuestEffects e={0}; uint64_t result=99;
    if(bytes)assert(cell_fs_mount(&m.files,"/app_home/vmx-frame.rgba",bytes,size));
    assert(hb_machine_frame(&m,10000,0,&result,&e)==PPU_OK);
    assert(result==want && !m.queue.flips && !m.queue.gcm && !e.scanout.valid);
    released(&m);hb_machine_reset(&m);
}
int main(int argc,char **argv) {
    assert(argc==3);
    uint8_t bytes[64];
    FILE *in=fopen(argv[1],"rb");assert(in);
    assert(fread(bytes,1,sizeof bytes,in)==sizeof bytes);
    assert(fgetc(in)==EOF && fclose(in)==0);
    HBGuestMachine m={0}; HBGuestEffects e={0}; uint64_t result=99;
    assert(cell_fs_mount(&m.files,"/app_home/vmx-frame.rgba",bytes,sizeof bytes));
    int rc=hb_machine_frame(&m,10000,0,&result,&e); /* native iOS budget */
    if(rc || !e.scanout.valid)fprintf(stderr,"VMX frame rc=%d result=%llu\n",rc,(unsigned long long)result);
    assert(rc==PPU_OK && result==0 && e.scanout.valid && m.guest.opened);
    assert(m.queue.gcm && m.queue.flips==1 && e.scanout.id==3 && m.queue.slots[3].pitch==64);
    released(&m);
    FILE *out=fopen(argv[2],"wb");assert(out);
    for(unsigned i=0;i<HB_SCAN_W*HB_SCAN_H;i++) {
        uint32_t word=e.scanout.argb[i];
        for(unsigned j=4;j;j--)assert(fputc((int)((word>>(8*(j-1)))&255u),out)!=EOF);
    }
    assert(fclose(out)==0);
    assert(hb_machine_frame(&m,10000,0,&result,&e)==PPU_OK && result==42 && !e.scanout.valid);
    hb_machine_reset(&m);
    invalid(NULL,0,2);
    invalid(bytes,sizeof bytes-1,3);
    return 0;
}
