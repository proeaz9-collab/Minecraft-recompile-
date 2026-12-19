#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>
static void check(const uint8_t *bytes,size_t len,uint64_t want) {
    CellFs files={0}; uint64_t actual=0;
    static const uint8_t index[]={0xa1,0x5e};
    assert(cell_fs_mount(&files,"/app_home/index.bin",index,sizeof index));
    assert(cell_fs_mount(&files,"/app_home/empty.dat",NULL,0));
    if(bytes) assert(cell_fs_mount(&files,"/app_home/data.bin",bytes,len));
    assert(ppu_guest_run(2000,&actual,ppu_lv2_dispatch,&files)==PPU_OK);
    if(actual!=want)fprintf(stderr,"filesystem guest exit 0x%llx != 0x%llx\n",(unsigned long long)actual,(unsigned long long)want);
    assert(actual==want);
    for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!files.fd[i].asset);
}
int main(void) {
    static const uint8_t a[]={0x17,0xd1,0x26,0x3b,0,0,0,42},
                         b[]={0x98,0x42,0x2a,0xe5,0x12,0x34,0x56,0x78};
    check(a,sizeof a,42);check(b,sizeof b,0x12345678);
    check(a,7,UINT64_MAX);
    check(a,3,UINT64_MAX);
    check(NULL,0,UINT64_C(0xffffffff80010006));
    puts("Imported file APIs: mounted-only directory listing, stat/fstat agreement, indexed read, short read, and cleanup verified.");
}
