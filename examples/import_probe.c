#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>
static void check(const uint8_t *bytes,size_t len,uint64_t want) {
    CellFs files={0}; uint64_t actual=0;
    if(bytes) assert(cell_fs_mount(&files,"/app_home/data.bin",bytes,len));
    assert(ppu_guest_run(500,&actual,ppu_lv2_dispatch,&files)==PPU_OK);
    assert(actual==want);
}
int main(void) {
    static const uint8_t a[]={0,0,0,42}, b[]={0x12,0x34,0x56,0x78};
    check(a,sizeof a,42);check(b,sizeof b,0x12345678);
    check(a,3,UINT64_MAX);
    check(NULL,0,UINT64_C(0xffffffff80010006));
    puts("Imported open/read/close: 42, changed asset, short read and missing asset verified.");
}
