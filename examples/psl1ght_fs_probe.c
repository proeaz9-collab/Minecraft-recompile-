#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>
static void check(const uint8_t *bytes,size_t len,uint8_t offset,uint64_t want) {
    CellFs files={0}; uint64_t actual=0;
    const uint8_t index[]={0,0,0,offset};
    assert(cell_fs_mount(&files,"/app_home/packs/ui/index.bin",index,sizeof index));
    assert(cell_fs_mount(&files,"/app_home/packs/fonts/glyph.bin",NULL,0));
    assert(cell_fs_mount(&files,"/app_home/packs/ui/empty.dat",NULL,0));
    if(bytes) assert(cell_fs_mount(&files,"/app_home/packs/ui/data.bin",bytes,len));
    assert(ppu_guest_run(2400,&actual,ppu_lv2_dispatch,&files)==PPU_OK);
    if(actual!=want)fprintf(stderr,"filesystem guest exit 0x%llx != 0x%llx\n",(unsigned long long)actual,(unsigned long long)want);
    assert(actual==want);
    for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!files.fd[i].asset);
}
int main(void) {
    static const uint8_t a[]={0x17,0xd1,0x26,0x3b,0,0,0,42},
                         b[]={0x98,0x42,0x2a,0xe5,0x2e,0xf4,0x16,0x95,0x12,0x34,0x56,0x78};
    check(a,sizeof a,4,42);check(b,sizeof b,8,0x12345678);
    check(a,7,4,UINT64_MAX);
    check(a,3,4,UINT64_MAX);
    check(a,sizeof a,0xff,UINT64_MAX);
    check(NULL,0,4,UINT64_C(0xffffffff80010006));
    puts("Imported resource loader: nested listing, stat/fstat agreement, file-driven index offsets, short reads and missing assets verified.");
}
