/* Fixture for the hand-written import_guest.s, not the PSL1GHT C guest. */
#include "ppu_lv2.h"
#include "rofs.h"
#include <assert.h>
#include <stdio.h>

static void check(const uint8_t *bytes,size_t len,uint64_t want,int closes) {
    CellFs files={0}; uint64_t actual=0;
    if(bytes) assert(cell_fs_mount(&files,"/app_home/data.bin",bytes,len));
    assert(ppu_guest_run(500,&actual,ppu_lv2_dispatch,&files)==PPU_OK);
    if(actual!=want)fprintf(stderr,"filesystem guest exit 0x%llx != 0x%llx\n",(unsigned long long)actual,(unsigned long long)want);
    assert(actual==want);
    if(closes)for(unsigned i=0;i<CELL_FS_FDS;i++)assert(!files.fd[i].asset);
}

int main(void) {
    static const uint8_t a[]={0,0,0,42}, b[]={0x12,0x34,0x56,0x78};
    check(a,sizeof a,42,1);
    check(b,sizeof b,0x12345678,1);
    /* The assembly guest exits directly after a short read; its local
     * descriptor table belongs to this check and is discarded afterwards. */
    check(a,2,UINT64_MAX,0);
    check(a,3,UINT64_MAX,0);
    check(NULL,0,UINT64_C(0xffffffff80010006),1);
    puts("Imported open/read/close: changed asset, both short-read paths and missing asset verified.");
}
